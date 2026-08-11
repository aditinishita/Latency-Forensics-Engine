
"""
Generate degradation replay benchmark artifacts from completed runs.

The script reads latency.db directly, reconstructs the same run-level warning
quality evidence exposed by /api/v1/degradation/evaluation/{run_id}, and writes:

  - degradation_benchmark.csv
  - degradation_benchmark.md

It is intentionally read-only against the database.
"""

from __future__ import annotations

import argparse
import csv
import sqlite3
from dataclasses import dataclass
from pathlib import Path
from typing import Any, Iterable


SCENARIOS = [
    ("Flash Crash", "flash_crash"),
    ("Liquidity Vacuum", "liquidity_drought"),
    ("Quote Stuffing", "quote_stuffing"),
    ("Opening Auction Burst", "opening_burst"),
    ("Risk Breach Drill", "risk_breach_drill"),
]


@dataclass
class BenchmarkRow:
    scenario: str
    run_id: int | None
    prediction_state: str
    degradation_class: str
    lead_orders: int
    lead_time_seconds: float
    precision: Any
    recall: Any
    false_alarm_rate: Any
    missed_breach_rate: Any
    outcome_observed: bool
    confidence_pct: float
    top_causes: str
    estimated_risk_usd: float


def latest_run_for_scenario(db: sqlite3.Connection, scenario_key: str) -> sqlite3.Row | None:
    if scenario_key == "risk_breach_drill":
        return db.execute(
            """
            SELECT * FROM runs
            WHERE COALESCE(risk_rejects, 0) > 0
               OR mode IN ('venue', 'chaos')
               OR config_name LIKE '%risk%'
            ORDER BY run_id DESC
            LIMIT 1
            """
        ).fetchone()

    return db.execute(
        """
        SELECT * FROM runs
        WHERE regime=? OR config_name LIKE ?
        ORDER BY run_id DESC
        LIMIT 1
        """,
        (scenario_key, f"%{scenario_key}%"),
    ).fetchone()


def top_causes(snapshot: sqlite3.Row | None) -> list[tuple[str, float]]:
    if snapshot is None:
        return []
    feature_names = [
        "ack_latency", "fill_variance", "cancel_skew", "sweep_depth",
        "queue_entropy", "heartbeat_wobble", "queue_pressure", "system_lag",
    ]
    causes = [(name, float(snapshot[f"a{i}"] or 0.0) * 100.0) for i, name in enumerate(feature_names)]
    causes.sort(key=lambda item: item[1], reverse=True)
    return causes[:3]


def degradation_class(causes: list[tuple[str, float]], run: sqlite3.Row | None) -> str:
    top = causes[0][0] if causes else "unknown"
    regime = (run["regime"] if run else "") or ""
    mode = (run["mode"] if run else "") or ""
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


def evaluate_run(db: sqlite3.Connection, scenario: str, run: sqlite3.Row | None) -> BenchmarkRow:
    if run is None:
        return BenchmarkRow(scenario, None, "NO_RUN", "UNKNOWN", 0, 0.0, "", "", "", "", False, 0.0, "", 0.0)

    run_id = int(run["run_id"])
    snaps = db.execute(
        "SELECT * FROM degradation_timeline WHERE run_id=? ORDER BY order_index ASC",
        (run_id,),
    ).fetchall()
    if not snaps:
        return BenchmarkRow(scenario, run_id, "NO_SIGNAL", "UNKNOWN", 0, 0.0, "", "", "", "", False, 0.0, "", 0.0)

    warning = next((s for s in snaps if float(s["health_score"]) < 80.0 or int(s["regime"]) != 0), None)
    p99_row = db.execute("SELECT p99_ns, throughput FROM metrics WHERE run_id=?", (run_id,)).fetchone()
    threshold = max(int(p99_row["p99_ns"] or 0) if p99_row else 0, 10000)
    throughput = int(p99_row["throughput"] or 0) if p99_row else 0
    spike = db.execute(
        "SELECT order_id,total_ns FROM spikes WHERE run_id=? AND total_ns>=? ORDER BY order_id ASC LIMIT 1",
        (run_id, threshold),
    ).fetchone()

    breach_order = int(spike["order_id"]) if spike else None
    warning_order = int(warning["order_index"]) if warning else None
    detected = warning_order is not None and breach_order is not None and warning_order < breach_order
    false_alarm = warning_order is not None and breach_order is None
    missed = warning_order is None and breach_order is not None
    lead_orders = max(0, (breach_order or 0) - (warning_order or 0)) if detected else 0
    lead_seconds = round(lead_orders / throughput, 6) if throughput > 0 else 0.0
    evidence = warning or snaps[-1]
    confidence = round(min(99.0, 45.0 + min(float(evidence["mahalanobis_d2"]) * 1.15, 35.0) + min((100.0 - float(evidence["health_score"])) * 0.28, 20.0)), 1)
    causes = top_causes(evidence)
    risk = round(max(0, lead_orders) * (confidence / 100.0) * 0.02 * 4.0, 2)

    if detected:
        state = "EARLY_WARNING"
        precision = 1.0
        recall = 1.0
        outcome_observed = True
    elif false_alarm:
        state = "FALSE_ALARM"
        precision = 0.0
        recall = ""
        outcome_observed = True
    elif missed:
        state = "MISSED_BREACH"
        precision = ""
        recall = 0.0
        outcome_observed = True
    elif warning:
        state = "WATCH"
        precision = ""
        recall = ""
        outcome_observed = False
    else:
        state = "HEALTHY"
        precision = ""
        recall = ""
        outcome_observed = False

    return BenchmarkRow(
        scenario=scenario,
        run_id=run_id,
        prediction_state=state,
        degradation_class=degradation_class(causes, run),
        lead_orders=lead_orders,
        lead_time_seconds=lead_seconds,
        precision=precision,
        recall=recall,
        false_alarm_rate=1.0 if false_alarm else ("" if not outcome_observed else 0.0),
        missed_breach_rate=1.0 if missed else ("" if not outcome_observed else 0.0),
        outcome_observed=outcome_observed,
        confidence_pct=confidence if warning else 0.0,
        top_causes="; ".join(f"{name}:{pct:.1f}%" for name, pct in causes),
        estimated_risk_usd=risk,
    )


def write_csv(path: Path, rows: Iterable[BenchmarkRow]) -> None:
    with path.open("w", newline="", encoding="utf-8") as fh:
        writer = csv.DictWriter(fh, fieldnames=list(BenchmarkRow.__dataclass_fields__.keys()))
        writer.writeheader()
        for row in rows:
            writer.writerow(row.__dict__)


def write_markdown(path: Path, rows: list[BenchmarkRow]) -> None:
    lines = [
        "# Degradation Replay Benchmark",
        "",
        "| Scenario | Run | State | Class | Lead Time | Precision | Recall | False Alarm | Missed Breach | Top Causes | Est. Risk |",
        "|---|---:|---|---|---:|---:|---:|---:|---:|---|---:|",
    ]
    for row in rows:
        run = row.run_id if row.run_id is not None else "-"
        lines.append(
            f"| {row.scenario} | {run} | {row.prediction_state} | {row.degradation_class} | "
            f"{row.lead_time_seconds:.6f}s | {row.precision if row.precision != '' else 'INSUFFICIENT_OUTCOME'} | "
            f"{row.recall if row.recall != '' else 'INSUFFICIENT_OUTCOME'} | "
            f"{row.false_alarm_rate if row.false_alarm_rate != '' else 'INSUFFICIENT_OUTCOME'} | "
            f"{row.missed_breach_rate if row.missed_breach_rate != '' else 'INSUFFICIENT_OUTCOME'} | {row.top_causes or '-'} | "
            f"${row.estimated_risk_usd:,.2f} |"
        )
    lines.extend([
        "",
        "Interpretation:",
        "- `EARLY_WARNING` means the predictor warned before the first observed latency spike breach.",
        "- `INSUFFICIENT_OUTCOME` means the run produced a warning but no confirmed breach or false alarm outcome.",
        "- Estimated risk is a lightweight execution-cost proxy, not a P&L accounting system.",
        "",
    ])
    path.write_text("\n".join(lines), encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--db", default="latency.db", help="Path to latency.db")
    parser.add_argument("--out-dir", default=".", help="Directory for benchmark artifacts")
    args = parser.parse_args()

    db_path = Path(args.db)
    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    db = sqlite3.connect(db_path)
    db.row_factory = sqlite3.Row
    try:
        rows = [
            evaluate_run(db, scenario, latest_run_for_scenario(db, key))
            for scenario, key in SCENARIOS
        ]
    finally:
        db.close()

    write_csv(out_dir / "degradation_benchmark.csv", rows)
    write_markdown(out_dir / "degradation_benchmark.md", rows)
    print(f"Wrote {out_dir / 'degradation_benchmark.csv'}")
    print(f"Wrote {out_dir / 'degradation_benchmark.md'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
