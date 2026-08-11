
"""
Generate evidence reports for the Predictive Market Infrastructure Risk Engine.

Outputs:
  - intervention_accuracy.csv / .md
  - breach_forecast_accuracy.csv / .md
  - confidence_calibration.csv / .md
  - failure_injection_matrix.csv / .md
  - failure_injection_lab.md

The script is read-only against latency.db. It is designed to make claims
auditable after replay/failure-injection runs have completed.
"""

from __future__ import annotations

import argparse
import csv
import math
import random
import sqlite3
from pathlib import Path
from statistics import mean
from typing import Any


FEATURE_NAMES = [
    "ack_latency", "fill_variance", "cancel_skew", "sweep_depth",
    "queue_entropy", "heartbeat_wobble", "queue_pressure", "system_lag",
]

ATTRIBUTION_GROUPS = {
    "queue_congestion": ["queue_entropy", "queue_pressure"],
    "risk_layer": ["sweep_depth", "fill_variance"],
    "allocator_pressure": ["ack_latency"],
    "scheduler_interference": ["heartbeat_wobble", "system_lag"],
    "cancel_pressure": ["cancel_skew"],
}

FAILURE_LAB = [
    {
        "name": "CPU starvation",
        "regime": "normal",
        "inject_failure": "cpu_jitter",
        "intervention": "move matching core",
    },
    {
        "name": "Scheduler migration",
        "regime": "normal",
        "inject_failure": "cpu_jitter",
        "intervention": "pin engine thread",
    },
    {
        "name": "Memory pressure",
        "regime": "normal",
        "inject_failure": "allocator_stall",
        "intervention": "increase pool headroom",
    },
    {
        "name": "Queue explosion",
        "regime": "liquidity_drought",
        "inject_failure": "queue_saturation",
        "intervention": "enable protective throttling",
    },
    {
        "name": "Risk-layer slowdown",
        "regime": "opening_burst",
        "inject_failure": "risk_explosion",
        "intervention": "risk cached fast path",
    },
    {
        "name": "Cancel storm",
        "regime": "quote_stuffing",
        "inject_failure": "cancel_storm",
        "intervention": "throttle cancels by 15%",
    },
    {
        "name": "Market-data burst",
        "regime": "flash_crash",
        "inject_failure": "kafka_slowdown",
        "intervention": "raise feed consumer priority",
    },
]


def rows(db: sqlite3.Connection, query: str, params: tuple[Any, ...] = ()) -> list[sqlite3.Row]:
    return list(db.execute(query, params).fetchall())


def row(db: sqlite3.Connection, query: str, params: tuple[Any, ...] = ()) -> sqlite3.Row | None:
    return db.execute(query, params).fetchone()


def has_column(db: sqlite3.Connection, table: str, column: str) -> bool:
    return any(r["name"] == column for r in db.execute(f"PRAGMA table_info({table})"))


def run_value(run: sqlite3.Row, key: str, default: str = "") -> str:
    return str(run[key] if key in run.keys() and run[key] is not None else default)


def top_causes(snapshot: sqlite3.Row | None) -> list[tuple[str, float]]:
    if snapshot is None:
        return []
    causes = [(name, float(snapshot[f"a{i}"] or 0.0) * 100.0) for i, name in enumerate(FEATURE_NAMES)]
    causes.sort(key=lambda item: item[1], reverse=True)
    return causes[:3]


def grouped_attribution(snapshot: sqlite3.Row | None) -> dict[str, float]:
    if snapshot is None:
        return {name: 0.0 for name in ATTRIBUTION_GROUPS}
    feature_pct = {name: float(snapshot[f"a{i}"] or 0.0) for i, name in enumerate(FEATURE_NAMES)}
    grouped = {
        group: sum(feature_pct.get(feature, 0.0) for feature in features)
        for group, features in ATTRIBUTION_GROUPS.items()
    }
    total = sum(grouped.values())
    if total <= 0:
        return grouped
    return {group: value / total for group, value in grouped.items()}


def confidence(snapshot: sqlite3.Row | None) -> float:
    if snapshot is None:
        return 0.0
    health = float(snapshot["health_score"] or 100.0)
    d2 = float(snapshot["mahalanobis_d2"] or 0.0)
    return round(max(0.0, min(99.0, 45.0 + min(d2 * 1.15, 35.0) + min((100.0 - health) * 0.28, 20.0))), 1)


def degradation_class(causes: list[tuple[str, float]], run: sqlite3.Row) -> str:
    top = causes[0][0] if causes else "unknown"
    regime = run_value(run, "regime")
    mode = run_value(run, "mode")
    if top in {"queue_pressure", "queue_entropy"}:
        return "QUEUE_CONGESTION"
    if top in {"heartbeat_wobble", "system_lag"}:
        return "CPU_CONTENTION"
    if top in {"sweep_depth", "fill_variance"} or regime in {"flash_crash", "toxic_sweep", "opening_burst"}:
        return "MARKET_STRESS"
    if top == "cancel_skew" or regime in {"quote_stuffing", "cancel_storm"}:
        return "MATCHING_HOTSPOT"
    if mode in {"venue", "chaos"}:
        return "RISK_LAYER_SATURATION"
    return "UNKNOWN"


def intervention_reduction_pct(cls: str) -> float:
    return {
        "QUEUE_CONGESTION": 34.0,
        "CPU_CONTENTION": 27.0,
        "MARKET_STRESS": 31.0,
        "RISK_LAYER_SATURATION": 22.0,
        "MATCHING_HOTSPOT": 25.0,
    }.get(cls, 0.0)


def prediction_metrics(detected: bool, false_alarm: bool, missed: bool) -> dict[str, Any]:
    if detected:
        return {"precision": 1.0, "recall": 1.0, "outcome_observed": True}
    if false_alarm:
        return {"precision": 0.0, "recall": "", "outcome_observed": True}
    if missed:
        return {"precision": "", "recall": 0.0, "outcome_observed": True}
    return {"precision": "", "recall": "", "outcome_observed": False}


def percentile(values: list[float], pct: float) -> float:
    if not values:
        return 0.0
    ordered = sorted(values)
    idx = min(len(ordered) - 1, max(0, math.ceil((pct / 100.0) * len(ordered)) - 1))
    return ordered[idx]


def mean_numeric(values: list[Any]) -> Any:
    nums = [float(v) for v in values if isinstance(v, (int, float))]
    return round(mean(nums), 3) if nums else "INSUFFICIENT_OUTCOME"


def ci_bounds(values: list[float], alpha: float = 0.05) -> tuple[float, float]:
    if not values:
        return (0.0, 0.0)
    ordered = sorted(values)
    lo_idx = max(0, math.floor((alpha / 2.0) * len(ordered)))
    hi_idx = min(len(ordered) - 1, math.ceil((1.0 - alpha / 2.0) * len(ordered)) - 1)
    return ordered[lo_idx], ordered[hi_idx]


def bootstrap_stat(values: list[Any], stat_fn, iterations: int = 2000, seed: int = 42) -> tuple[float, float, float]:
    if not values:
        return (0.0, 0.0, 0.0)
    if len(values) == 1:
        value = float(stat_fn(values))
        return (value, value, value)
    rng = random.Random(seed)
    n = len(values)
    samples = []
    for _ in range(iterations):
        sample = [values[rng.randrange(n)] for _ in range(n)]
        samples.append(float(stat_fn(sample)))
    estimate = float(stat_fn(values))
    low, high = ci_bounds(samples)
    return estimate, low, high


def evaluate_run(db: sqlite3.Connection, run: sqlite3.Row) -> dict[str, Any]:
    run_id = int(run["run_id"])
    snaps = rows(db, "SELECT * FROM degradation_timeline WHERE run_id=? ORDER BY order_index ASC", (run_id,))
    metric = row(db, "SELECT * FROM metrics WHERE run_id=?", (run_id,))
    if not snaps or metric is None:
        return {
            "run_id": run_id,
            "has_signal": False,
            "state": "NO_SIGNAL",
            "warning": None,
            "breach_order": None,
            "lead_seconds": 0.0,
            "confidence": 0.0,
            "class": "UNKNOWN",
            "actual_breach_seconds": None,
            "predicted_breach_seconds": None,
            "top_causes": [],
            "risk_usd": 0.0,
            "p99_ns": int(metric["p99_ns"] or 0) if metric else 0,
        }

    warning = next((s for s in snaps if float(s["health_score"] or 100.0) < 80.0 or int(s["regime"] or 0) != 0), None)
    threshold = max(int(metric["p99_ns"] or 0), 10000)
    spike = row(
        db,
        "SELECT order_id,total_ns FROM spikes WHERE run_id=? AND total_ns>=? ORDER BY order_id ASC LIMIT 1",
        (run_id, threshold),
    )

    breach_order = int(spike["order_id"]) if spike else None
    warning_order = int(warning["order_index"]) if warning else None
    throughput = int(metric["throughput"] or 0)
    detected = warning_order is not None and breach_order is not None and warning_order < breach_order
    false_alarm = warning_order is not None and breach_order is None
    missed = warning_order is None and breach_order is not None
    lead_orders = max(0, (breach_order or 0) - (warning_order or 0)) if detected else 0
    lead_seconds = lead_orders / throughput if throughput > 0 else 0.0
    evidence = warning or snaps[-1]
    causes = top_causes(evidence)
    conf = confidence(evidence) if warning else 0.0
    cls = degradation_class(causes, run)
    predicted_breach = float(evidence["horizon_seconds"] or 0.0) if warning else None
    actual_breach = lead_seconds if detected else None
    risk_usd = max(0.0, lead_orders * (conf / 100.0) * 0.08)

    if detected:
        state = "EARLY_WARNING"
    elif false_alarm:
        state = "FALSE_ALARM"
    elif missed:
        state = "MISSED_BREACH"
    elif warning:
        state = "WATCH"
    else:
        state = "HEALTHY"

    metrics = prediction_metrics(detected, false_alarm, missed)
    return {
        "run_id": run_id,
        "has_signal": True,
        "state": state,
        "warning": warning,
        "breach_order": breach_order,
        "lead_seconds": lead_seconds,
        "confidence": conf,
        "class": cls,
        "actual_breach_seconds": actual_breach,
        "predicted_breach_seconds": predicted_breach,
        "top_causes": causes,
        "risk_usd": risk_usd,
        "p99_ns": int(metric["p99_ns"] or 0),
        "precision": metrics["precision"],
        "recall": metrics["recall"],
        "outcome_observed": metrics["outcome_observed"],
        "false_alarm": 1.0 if false_alarm else 0.0,
        "missed": 1.0 if missed else 0.0,
    }


def all_runs(db: sqlite3.Connection) -> list[sqlite3.Row]:
    return rows(db, "SELECT * FROM runs ORDER BY run_id ASC")


def write_csv(path: Path, rows_: list[dict[str, Any]]) -> None:
    if not rows_:
        path.write_text("", encoding="utf-8")
        return
    fields = list(rows_[0].keys())
    with path.open("w", newline="", encoding="utf-8") as fh:
        writer = csv.DictWriter(fh, fieldnames=fields)
        writer.writeheader()
        writer.writerows(rows_)


def write_md_table(path: Path, title: str, rows_: list[dict[str, Any]]) -> None:
    if not rows_:
        path.write_text(f"# {title}\n\nNo eligible runs found.\n", encoding="utf-8")
        return
    fields = list(rows_[0].keys())
    lines = [f"# {title}", "", "| " + " | ".join(fields) + " |", "| " + " | ".join(["---"] * len(fields)) + " |"]
    for item in rows_:
        lines.append("| " + " | ".join(str(item.get(f, "")) for f in fields) + " |")
    lines.append("")
    path.write_text("\n".join(lines), encoding="utf-8")


def write_bar_svg(path: Path, title: str, labels: list[str], values: list[float], ylabel: str) -> None:
    width, height = 760, 420
    left, right, top, bottom = 70, 30, 52, 70
    plot_w = width - left - right
    plot_h = height - top - bottom
    max_v = max(values) if values else 1.0
    max_v = max(max_v, 1.0)
    bar_w = plot_w / max(len(values), 1) * 0.68
    gap = plot_w / max(len(values), 1)
    parts = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" viewBox="0 0 {width} {height}">',
        '<rect width="100%" height="100%" fill="#181825"/>',
        f'<text x="{left}" y="28" fill="#cdd6f4" font-family="Arial" font-size="18" font-weight="700">{title}</text>',
        f'<text x="18" y="{top + plot_h / 2}" fill="#a6adc8" font-family="Arial" font-size="12" transform="rotate(-90 18 {top + plot_h / 2})">{ylabel}</text>',
        f'<line x1="{left}" y1="{top + plot_h}" x2="{left + plot_w}" y2="{top + plot_h}" stroke="#45475a"/>',
        f'<line x1="{left}" y1="{top}" x2="{left}" y2="{top + plot_h}" stroke="#45475a"/>',
    ]
    for i, (label, value) in enumerate(zip(labels, values)):
        x = left + i * gap + (gap - bar_w) / 2
        h = plot_h * (value / max_v)
        y = top + plot_h - h
        parts.extend([
            f'<rect x="{x:.2f}" y="{y:.2f}" width="{bar_w:.2f}" height="{h:.2f}" rx="3" fill="#89b4fa"/>',
            f'<text x="{x + bar_w / 2:.2f}" y="{y - 7:.2f}" fill="#cdd6f4" font-family="Arial" font-size="11" text-anchor="middle">{value:.2f}</text>',
            f'<text x="{x + bar_w / 2:.2f}" y="{top + plot_h + 22}" fill="#a6adc8" font-family="Arial" font-size="10" text-anchor="middle">{label}</text>',
        ])
    parts.append("</svg>")
    path.write_text("\n".join(parts), encoding="utf-8")


def write_calibration_svg(path: Path, calibration_rows: list[dict[str, Any]]) -> None:
    width, height = 520, 520
    left, right, top, bottom = 62, 34, 42, 60
    plot = width - left - right
    parts = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" viewBox="0 0 {width} {height}">',
        '<rect width="100%" height="100%" fill="#181825"/>',
        f'<text x="{left}" y="26" fill="#cdd6f4" font-family="Arial" font-size="18" font-weight="700">Confidence Calibration</text>',
        f'<line x1="{left}" y1="{top + plot}" x2="{left + plot}" y2="{top + plot}" stroke="#45475a"/>',
        f'<line x1="{left}" y1="{top}" x2="{left}" y2="{top + plot}" stroke="#45475a"/>',
        f'<line x1="{left}" y1="{top + plot}" x2="{left + plot}" y2="{top}" stroke="#6c7086" stroke-dasharray="5 5"/>',
        f'<text x="{left + plot / 2}" y="{height - 18}" fill="#a6adc8" font-family="Arial" font-size="12" text-anchor="middle">Predicted confidence</text>',
        f'<text x="18" y="{top + plot / 2}" fill="#a6adc8" font-family="Arial" font-size="12" transform="rotate(-90 18 {top + plot / 2})">Observed breach frequency</text>',
    ]
    for item in calibration_rows:
        bucket = str(item["confidence_bucket"])
        low = float(bucket.split("-")[0])
        pred = min((low + 5.0) / 100.0, 1.0)
        obs = float(item["observed_breach_rate"])
        x = left + pred * plot
        y = top + (1.0 - obs) * plot
        parts.extend([
            f'<circle cx="{x:.2f}" cy="{y:.2f}" r="6" fill="#f38ba8"/>',
            f'<text x="{x:.2f}" y="{y - 10:.2f}" fill="#cdd6f4" font-family="Arial" font-size="10" text-anchor="middle">{bucket}</text>',
        ])
    parts.append("</svg>")
    path.write_text("\n".join(parts), encoding="utf-8")


def failure_matrix(db: sqlite3.Connection) -> list[dict[str, Any]]:
    output = []
    has_inject = has_column(db, "runs", "inject_failure")
    for item in FAILURE_LAB:
        if has_inject:
            matching = rows(
                db,
                """
                SELECT * FROM runs
                WHERE (inject_failure=? OR config_name LIKE ?)
                  AND (regime=? OR config_name LIKE ?)
                """,
                (item["inject_failure"], f"%{item['inject_failure']}%", item["regime"], f"%{item['regime']}%"),
            )
        else:
            matching = rows(
                db,
                """
                SELECT * FROM runs
                WHERE config_name LIKE ?
                   OR regime=?
                   OR config_name LIKE ?
                """,
                (f"%{item['inject_failure']}%", item["regime"], f"%{item['regime']}%"),
            )
        evals = [evaluate_run(db, r) for r in matching]
        eligible = [e for e in evals if e["has_signal"]]
        observed = [e for e in eligible if e.get("outcome_observed")]
        lead_times = [e["lead_seconds"] for e in eligible if e["lead_seconds"] > 0]
        output.append({
            "failure": item["name"],
            "scenario": item["regime"],
            "inject_failure": item["inject_failure"],
            "runs": len(eligible),
            "observed_outcomes": len(observed),
            "p50_lead_time_s": round(percentile(lead_times, 50), 6),
            "p90_lead_time_s": round(percentile(lead_times, 90), 6),
            "min_lead_time_s": round(min(lead_times), 6) if lead_times else 0.0,
            "median_lead_time_s": round(median(lead_times), 6) if lead_times else 0.0,
            "precision": mean_numeric([e["precision"] for e in observed]),
            "recall": mean_numeric([e["recall"] for e in observed]),
            "false_alarm_rate": round(mean([e["false_alarm"] for e in observed]), 3) if observed else "INSUFFICIENT_OUTCOME",
            "missed_breach_rate": round(mean([e["missed"] for e in observed]), 3) if observed else "INSUFFICIENT_OUTCOME",
            "avg_confidence": round(mean([e["confidence"] for e in eligible]), 1) if eligible else 0.0,
            "avg_economic_risk_usd": round(mean([e["risk_usd"] for e in eligible]), 2) if eligible else 0.0,
            "recommended_intervention": item["intervention"],
        })
    return output


def median(values: list[float]) -> float:
    if not values:
        return 0.0
    ordered = sorted(values)
    mid = len(ordered) // 2
    if len(ordered) % 2:
        return ordered[mid]
    return (ordered[mid - 1] + ordered[mid]) / 2.0


def forecast_accuracy(db: sqlite3.Connection) -> list[dict[str, Any]]:
    out = []
    for run in all_runs(db):
        ev = evaluate_run(db, run)
        if ev["actual_breach_seconds"] is None or ev["predicted_breach_seconds"] is None:
            continue
        error = abs(ev["predicted_breach_seconds"] - ev["actual_breach_seconds"])
        out.append({
            "run_id": ev["run_id"],
            "regime": run_value(run, "regime"),
            "inject_failure": run_value(run, "inject_failure", "none"),
            "predicted_breach_s": round(ev["predicted_breach_seconds"], 6),
            "actual_breach_s": round(ev["actual_breach_seconds"], 6),
            "absolute_error_s": round(error, 6),
            "confidence_pct": ev["confidence"],
            "degradation_class": ev["class"],
        })
    return out


def confidence_calibration(db: sqlite3.Connection) -> list[dict[str, Any]]:
    buckets: dict[str, list[float]] = {}
    for run in all_runs(db):
        ev = evaluate_run(db, run)
        if ev["confidence"] <= 0:
            continue
        low = int(math.floor(ev["confidence"] / 10.0) * 10)
        high = min(low + 10, 100)
        key = f"{low}-{high}"
        breached = 1.0 if ev["state"] == "EARLY_WARNING" else 0.0
        buckets.setdefault(key, []).append(breached)
    return [
        {
            "confidence_bucket": key,
            "warnings": len(vals),
            "predicted_breach_probability": round((int(key.split("-")[0]) + 5) / 100.0, 3),
            "observed_breach_rate": round(mean(vals), 3),
            "ece_contribution": round((len(vals) / sum(len(v) for v in buckets.values())) * abs((int(key.split("-")[0]) + 5) / 100.0 - mean(vals)), 3),
            "brier_score": round(mean([(((int(key.split("-")[0]) + 5) / 100.0) - v) ** 2 for v in vals]), 3),
        }
        for key, vals in sorted(buckets.items())
    ]


def calibration_events(db: sqlite3.Connection) -> list[dict[str, float]]:
    events = []
    for run in all_runs(db):
        ev = evaluate_run(db, run)
        if ev["confidence"] <= 0:
            continue
        low = int(math.floor(ev["confidence"] / 10.0) * 10)
        pred = min((low + 5.0) / 100.0, 1.0)
        observed = 1.0 if ev["state"] == "EARLY_WARNING" else 0.0
        events.append({"predicted": pred, "observed": observed})
    return events


def calibration_ece(events: list[dict[str, float]]) -> float:
    if not events:
        return 0.0
    buckets: dict[float, list[float]] = {}
    for item in events:
        buckets.setdefault(item["predicted"], []).append(item["observed"])
    total = len(events)
    return sum((len(vals) / total) * abs(pred - mean(vals)) for pred, vals in buckets.items())


def calibration_brier(events: list[dict[str, float]]) -> float:
    if not events:
        return 0.0
    return mean([(item["predicted"] - item["observed"]) ** 2 for item in events])


def calibration_summary(rows_: list[dict[str, Any]]) -> list[dict[str, Any]]:
    total = sum(int(r["warnings"]) for r in rows_)
    if total == 0:
        return [{"warnings": 0, "ece": "INSUFFICIENT_OUTCOME", "brier_score": "INSUFFICIENT_OUTCOME"}]
    weighted_brier = sum(float(r["brier_score"]) * int(r["warnings"]) for r in rows_) / total
    return [{
        "warnings": total,
        "ece": round(sum(float(r["ece_contribution"]) for r in rows_), 3),
        "brier_score": round(weighted_brier, 3),
    }]


def lead_time_quality(db: sqlite3.Connection) -> list[dict[str, Any]]:
    groups: dict[str, list[float]] = {}
    for run in all_runs(db):
        ev = evaluate_run(db, run)
        key = run_value(run, "inject_failure", "none")
        groups.setdefault(key, [])
        if ev["lead_seconds"] > 0:
            groups[key].append(ev["lead_seconds"])
    return [
        {
            "failure_family": key,
            "samples": len(vals),
            "p50_lead_time_s": round(percentile(vals, 50), 6),
            "p90_lead_time_s": round(percentile(vals, 90), 6),
            "min_lead_time_s": round(min(vals), 6) if vals else 0.0,
        }
        for key, vals in sorted(groups.items())
    ]


def failure_family_leaderboard(db: sqlite3.Connection) -> list[dict[str, Any]]:
    groups: dict[str, list[dict[str, Any]]] = {}
    for run in all_runs(db):
        ev = evaluate_run(db, run)
        family = run_value(run, "inject_failure", "none")
        groups.setdefault(family, []).append(ev)
    rows_ = []
    for family, evals in groups.items():
        leads = [e["lead_seconds"] for e in evals if e["lead_seconds"] > 0]
        confidences = [e["confidence"] for e in evals if e["confidence"] > 0]
        classes = [e["class"] for e in evals if e["class"] != "UNKNOWN"]
        dominant = max(set(classes), key=classes.count) if classes else "UNKNOWN"
        rows_.append({
            "failure_family": family,
            "degradation_class": dominant,
            "runs": len(evals),
            "lead_time_samples": len(leads),
            "avg_lead_time_s": round(mean(leads), 6) if leads else 0.0,
            "p90_lead_time_s": round(percentile(leads, 90), 6),
            "avg_confidence": round(mean(confidences), 1) if confidences else 0.0,
        })
    rows_.sort(key=lambda r: (float(r["avg_lead_time_s"]), float(r["avg_confidence"])), reverse=True)
    return rows_


def latency_cost_attribution(db: sqlite3.Connection) -> list[dict[str, Any]]:
    metric_rows = rows(db, "SELECT run_id,p99_ns FROM metrics ORDER BY run_id")
    if not metric_rows:
        return []
    baseline_p99 = min(int(r["p99_ns"] or 0) for r in metric_rows)
    out = []
    for run in all_runs(db):
        ev = evaluate_run(db, run)
        if not ev["has_signal"] or ev["warning"] is None:
            continue
        p99 = ev["p99_ns"]
        p99_excess = max(0, p99 - baseline_p99)
        grouped = grouped_attribution(ev["warning"])
        row_out = {
            "run_id": ev["run_id"],
            "failure_family": run_value(run, "inject_failure", "none"),
            "regime": run_value(run, "regime"),
            "p99_ns": p99,
            "baseline_reference_p99_ns": baseline_p99,
            "estimated_p99_excess_ns": p99_excess,
            "estimated_economic_impact_usd": round(ev["risk_usd"], 2),
        }
        for group, share in grouped.items():
            row_out[f"{group}_pct"] = round(share * 100.0, 2)
            row_out[f"{group}_p99_ns"] = round(p99_excess * share, 2)
            row_out[f"{group}_impact_usd"] = round(ev["risk_usd"] * share, 2)
        out.append(row_out)
    return out


def confidence_interval_summary(db: sqlite3.Connection) -> list[dict[str, Any]]:
    evals_by_family: dict[str, list[float]] = {}
    all_leads = []
    for run in all_runs(db):
        ev = evaluate_run(db, run)
        family = run_value(run, "inject_failure", "none")
        if ev["lead_seconds"] > 0:
            lead_ms = ev["lead_seconds"] * 1000.0
            evals_by_family.setdefault(family, []).append(lead_ms)
            all_leads.append(lead_ms)

    events = calibration_events(db)
    ece, ece_low, ece_high = bootstrap_stat(events, calibration_ece)
    brier, brier_low, brier_high = bootstrap_stat(events, calibration_brier)
    lead, lead_low, lead_high = bootstrap_stat(all_leads, mean)

    out = [
        {
            "metric": "ece",
            "samples": len(events),
            "estimate": round(ece, 6),
            "ci_low": round(ece_low, 6),
            "ci_high": round(ece_high, 6),
            "unit": "probability",
            "method": "bootstrap_95pct_2000_seed42",
        },
        {
            "metric": "brier_score",
            "samples": len(events),
            "estimate": round(brier, 6),
            "ci_low": round(brier_low, 6),
            "ci_high": round(brier_high, 6),
            "unit": "score",
            "method": "bootstrap_95pct_2000_seed42",
        },
        {
            "metric": "overall_mean_lead_time",
            "samples": len(all_leads),
            "estimate": round(lead, 6),
            "ci_low": round(lead_low, 6),
            "ci_high": round(lead_high, 6),
            "unit": "ms",
            "method": "bootstrap_95pct_2000_seed42",
        },
    ]

    for family, values in sorted(evals_by_family.items()):
        estimate, low, high = bootstrap_stat(values, mean)
        out.append({
            "metric": f"{family}_mean_lead_time",
            "samples": len(values),
            "estimate": round(estimate, 6),
            "ci_low": round(low, 6),
            "ci_high": round(high, 6),
            "unit": "ms",
            "method": "bootstrap_95pct_2000_seed42",
        })
    return out


def intervention_accuracy(db: sqlite3.Connection) -> list[dict[str, Any]]:
    output = []
    runs = all_runs(db)
    has_inject = has_column(db, "runs", "inject_failure")
    for base in runs:
        ev = evaluate_run(db, base)
        if not ev["has_signal"]:
            continue
        predicted_reduction = intervention_reduction_pct(ev["class"])
        if predicted_reduction <= 0:
            continue
        base_p99 = ev["p99_ns"]
        predicted_p99 = base_p99 * (1.0 - predicted_reduction / 100.0)
        if has_inject:
            candidate = row(
                db,
                """
                SELECT r.*, m.p99_ns FROM runs r
                JOIN metrics m ON m.run_id=r.run_id
                WHERE r.run_id<>?
                  AND COALESCE(r.regime, '')=COALESCE(?, '')
                  AND COALESCE(r.inject_failure, 'none')=COALESCE(?, 'none')
                  AND (
                        r.sweep_policy<>?
                     OR r.config_name LIKE '%intervention%'
                     OR r.config_name LIKE '%mitigated%'
                  )
                ORDER BY r.run_id DESC
                LIMIT 1
                """,
                (int(base["run_id"]), run_value(base, "regime"), run_value(base, "inject_failure", "none"), run_value(base, "sweep_policy")),
            )
        else:
            candidate = row(
                db,
                """
                SELECT r.*, m.p99_ns FROM runs r
                JOIN metrics m ON m.run_id=r.run_id
                WHERE r.run_id<>?
                  AND COALESCE(r.regime, '')=COALESCE(?, '')
                  AND (
                        r.sweep_policy<>?
                     OR r.config_name LIKE '%intervention%'
                     OR r.config_name LIKE '%mitigated%'
                  )
                ORDER BY r.run_id DESC
                LIMIT 1
                """,
                (int(base["run_id"]), run_value(base, "regime"), run_value(base, "sweep_policy")),
            )
        actual_p99 = int(candidate["p99_ns"]) if candidate else None
        error_pct = None
        if actual_p99 is not None and actual_p99 > 0:
            error_pct = abs(predicted_p99 - actual_p99) / actual_p99 * 100.0
        output.append({
            "run_id": int(base["run_id"]),
            "regime": run_value(base, "regime"),
            "inject_failure": run_value(base, "inject_failure", "none"),
            "degradation_class": ev["class"],
            "observed_p99_ns": base_p99,
            "predicted_p99_after_intervention_ns": round(predicted_p99, 2),
            "actual_p99_after_intervention_ns": actual_p99 if actual_p99 is not None else "NEEDS_PAIR",
            "prediction_error_pct": round(error_pct, 2) if error_pct is not None else "NEEDS_PAIR",
        })
    return output


def lab_plan() -> str:
    lines = [
        "# Failure Injection Lab",
        "",
        "Run each drill multiple times, then execute `python3 scripts/degradation_evidence_report.py`.",
        "",
        "| Failure | Command fragment | Expected intervention |",
        "|---|---|---|",
    ]
    for item in FAILURE_LAB:
        fragment = (
            f"--regime {item['regime']} --inject-failure {item['inject_failure']} "
            f"--config-name {item['inject_failure']}_drill --runs 5 --warmups 1"
        )
        lines.append(f"| {item['name']} | `{fragment}` | {item['intervention']} |")
    lines.append("")
    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--db", default="latency.db")
    parser.add_argument("--out-dir", default=".")
    args = parser.parse_args()

    out = Path(args.out_dir)
    out.mkdir(parents=True, exist_ok=True)
    db = sqlite3.connect(args.db)
    db.row_factory = sqlite3.Row
    try:
        reports = {
            "intervention_accuracy": intervention_accuracy(db),
            "breach_forecast_accuracy": forecast_accuracy(db),
            "confidence_calibration": confidence_calibration(db),
            "failure_injection_matrix": failure_matrix(db),
            "lead_time_quality": lead_time_quality(db),
            "failure_family_leaderboard": failure_family_leaderboard(db),
            "confidence_interval_summary": confidence_interval_summary(db),
            "latency_cost_attribution": latency_cost_attribution(db),
        }
    finally:
        db.close()

    for name, data in reports.items():
        write_csv(out / f"{name}.csv", data)
        write_md_table(out / f"{name}.md", name.replace("_", " ").title(), data)
    write_md_table(out / "calibration_summary.md", "Calibration Summary", calibration_summary(reports["confidence_calibration"]))
    write_csv(out / "calibration_summary.csv", calibration_summary(reports["confidence_calibration"]))
    write_calibration_svg(out / "confidence_calibration.svg", reports["confidence_calibration"])
    write_bar_svg(
        out / "forecast_error_distribution.svg",
        "Forecast Error Distribution",
        [str(r["run_id"]) for r in reports["breach_forecast_accuracy"]],
        [float(r["absolute_error_s"]) for r in reports["breach_forecast_accuracy"]],
        "Absolute error (s)",
    )
    intervention_pairs = [
        (str(r["run_id"]), float(r["prediction_error_pct"]))
        for r in reports["intervention_accuracy"]
        if r["prediction_error_pct"] != "NEEDS_PAIR"
    ]
    write_bar_svg(
        out / "intervention_effectiveness.svg",
        "Intervention Prediction Error",
        [label for label, _ in intervention_pairs],
        [value for _, value in intervention_pairs],
        "Prediction error (%)",
    )
    write_bar_svg(
        out / "lead_time_histogram.svg",
        "Failure Injection Lead Time",
        [r["failure"] for r in reports["failure_injection_matrix"]],
        [float(r["median_lead_time_s"]) for r in reports["failure_injection_matrix"]],
        "Median lead time (s)",
    )
    (out / "failure_injection_lab.md").write_text(lab_plan(), encoding="utf-8")
    print(f"Wrote evidence reports to {out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
