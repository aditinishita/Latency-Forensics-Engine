
"""
Rank counterfactual interventions for a completed degradation run.

Example:
  python3 scripts/degradation_counterfactual_replayer.py --run-id 42 --db latency.db --out-dir .

Outputs:
  - counterfactual_<run_id>.csv
  - counterfactual_<run_id>.md
  - counterfactual_<run_id>.svg
"""

from __future__ import annotations

import argparse
import csv
import sqlite3
from pathlib import Path
from typing import Any


INTERVENTIONS = [
    {
        "action": "throttle cancels by 15%",
        "classes": {"QUEUE_CONGESTION", "MATCHING_HOTSPOT"},
        "p99_reduction": 0.34,
        "throughput_gain": 0.08,
        "spike_reduction": 0.30,
        "risk_reduction": 0.38,
    },
    {
        "action": "move matching core",
        "classes": {"CPU_CONTENTION"},
        "p99_reduction": 0.27,
        "throughput_gain": 0.09,
        "spike_reduction": 0.24,
        "risk_reduction": 0.31,
    },
    {
        "action": "disable expensive telemetry",
        "classes": {"CPU_CONTENTION", "RISK_LAYER_SATURATION"},
        "p99_reduction": 0.16,
        "throughput_gain": 0.06,
        "spike_reduction": 0.15,
        "risk_reduction": 0.18,
    },
    {
        "action": "enable toxic sweep defense",
        "classes": {"MARKET_STRESS"},
        "p99_reduction": 0.31,
        "throughput_gain": 0.05,
        "spike_reduction": 0.28,
        "risk_reduction": 0.35,
    },
    {
        "action": "risk cached fast path",
        "classes": {"RISK_LAYER_SATURATION"},
        "p99_reduction": 0.22,
        "throughput_gain": 0.14,
        "spike_reduction": 0.18,
        "risk_reduction": 0.24,
    },
]


def row(db: sqlite3.Connection, query: str, params: tuple[Any, ...] = ()) -> sqlite3.Row | None:
    return db.execute(query, params).fetchone()


def rows(db: sqlite3.Connection, query: str, params: tuple[Any, ...] = ()) -> list[sqlite3.Row]:
    return list(db.execute(query, params).fetchall())


def run_value(run: sqlite3.Row, key: str, default: str = "") -> str:
    return str(run[key] if key in run.keys() and run[key] is not None else default)


def classify(run: sqlite3.Row, snapshot: sqlite3.Row | None) -> str:
    if snapshot is None:
        return "UNKNOWN"
    attrs = [(i, float(snapshot[f"a{i}"] or 0.0)) for i in range(8)]
    attrs.sort(key=lambda item: item[1], reverse=True)
    top = attrs[0][0]
    regime = run_value(run, "regime")
    mode = run_value(run, "mode")
    if top in {4, 6}:
        return "QUEUE_CONGESTION"
    if top in {5, 7}:
        return "CPU_CONTENTION"
    if top in {1, 3} or regime in {"flash_crash", "toxic_sweep", "opening_burst"}:
        return "MARKET_STRESS"
    if top == 2 or regime in {"quote_stuffing", "cancel_storm"}:
        return "MATCHING_HOTSPOT"
    if mode in {"venue", "chaos"}:
        return "RISK_LAYER_SATURATION"
    return "UNKNOWN"


def base_loss(metric: sqlite3.Row, spike_count: int) -> float:
    p99 = float(metric["p99_ns"] or 0)
    p999 = float(metric["p999_ns"] or p99)
    return round((p99 * 0.12 + p999 * 0.03 + spike_count * 18.0) / 1000.0, 2)


def paired_actual(db: sqlite3.Connection, run: sqlite3.Row, action: str) -> tuple[int | None, int | None]:
    token = action.split()[0]
    candidate = row(
        db,
        """
        SELECT r.run_id,m.p99_ns FROM runs r
        JOIN metrics m ON m.run_id=r.run_id
        WHERE r.run_id<>?
          AND COALESCE(r.regime, '')=COALESCE(?, '')
          AND (
               r.config_name LIKE ?
            OR r.config_name LIKE '%counterfactual%'
            OR r.config_name LIKE '%mitigated%'
          )
        ORDER BY r.run_id DESC
        LIMIT 1
        """,
        (int(run["run_id"]), run_value(run, "regime"), f"%{token}%"),
    )
    if not candidate:
        return None, None
    return int(candidate["run_id"]), int(candidate["p99_ns"])


def counterfactuals(db: sqlite3.Connection, run_id: int) -> list[dict[str, Any]]:
    run = row(db, "SELECT * FROM runs WHERE run_id=?", (run_id,))
    metric = row(db, "SELECT * FROM metrics WHERE run_id=?", (run_id,))
    if run is None or metric is None:
        raise SystemExit(f"Run {run_id} not found or has no metrics")
    snapshot = row(db, "SELECT * FROM degradation_timeline WHERE run_id=? ORDER BY order_index DESC LIMIT 1", (run_id,))
    spike_count = int(row(db, "SELECT COUNT(*) AS n FROM spikes WHERE run_id=?", (run_id,))["n"])
    cls = classify(run, snapshot)
    loss = base_loss(metric, spike_count)
    observed = {
        "rank": 0,
        "action": "observed",
        "degradation_class": cls,
        "predicted_p99_ns": int(metric["p99_ns"] or 0),
        "predicted_throughput": int(metric["throughput"] or 0),
        "predicted_spikes": spike_count,
        "predicted_economic_loss_usd": loss,
        "paired_run_id": "",
        "actual_p99_ns": "",
        "prediction_error_pct": "",
    }

    candidates = []
    for item in INTERVENTIONS:
        class_boost = 1.0 if cls in item["classes"] else 0.45
        p99 = int(float(metric["p99_ns"] or 0) * (1.0 - item["p99_reduction"] * class_boost))
        throughput = int(float(metric["throughput"] or 0) * (1.0 + item["throughput_gain"] * class_boost))
        spikes = int(spike_count * (1.0 - item["spike_reduction"] * class_boost))
        risk = round(loss * (1.0 - item["risk_reduction"] * class_boost), 2)
        paired_id, actual_p99 = paired_actual(db, run, item["action"])
        error = ""
        if actual_p99:
            error = round(abs(p99 - actual_p99) / actual_p99 * 100.0, 2)
        candidates.append({
            "rank": 0,
            "action": item["action"],
            "degradation_class": cls,
            "predicted_p99_ns": p99,
            "predicted_throughput": throughput,
            "predicted_spikes": spikes,
            "predicted_economic_loss_usd": risk,
            "paired_run_id": paired_id or "",
            "actual_p99_ns": actual_p99 or "",
            "prediction_error_pct": error,
        })

    candidates.sort(key=lambda item: (item["predicted_economic_loss_usd"], item["predicted_p99_ns"]))
    for idx, item in enumerate(candidates, start=1):
        item["rank"] = idx
    return [observed] + candidates


def write_csv(path: Path, data: list[dict[str, Any]]) -> None:
    with path.open("w", newline="", encoding="utf-8") as fh:
        writer = csv.DictWriter(fh, fieldnames=list(data[0].keys()))
        writer.writeheader()
        writer.writerows(data)


def write_md(path: Path, run_id: int, data: list[dict[str, Any]]) -> None:
    fields = list(data[0].keys())
    lines = [
        f"# Counterfactual Replay Run {run_id}",
        "",
        "| " + " | ".join(fields) + " |",
        "| " + " | ".join(["---"] * len(fields)) + " |",
    ]
    for item in data:
        lines.append("| " + " | ".join(str(item.get(f, "")) for f in fields) + " |")
    lines.append("")
    path.write_text("\n".join(lines), encoding="utf-8")


def write_svg(path: Path, data: list[dict[str, Any]]) -> None:
    candidates = [d for d in data if d["action"] != "observed"]
    width, height = 820, 420
    left, top, bottom, right = 80, 48, 86, 30
    plot_w = width - left - right
    plot_h = height - top - bottom
    max_v = max([float(d["predicted_p99_ns"]) for d in data] + [1.0])
    gap = plot_w / max(len(data), 1)
    bar_w = gap * 0.62
    parts = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" viewBox="0 0 {width} {height}">',
        '<rect width="100%" height="100%" fill="#181825"/>',
        f'<text x="{left}" y="28" fill="#cdd6f4" font-family="Arial" font-size="18" font-weight="700">Counterfactual p99 Replay</text>',
        f'<line x1="{left}" y1="{top + plot_h}" x2="{left + plot_w}" y2="{top + plot_h}" stroke="#45475a"/>',
        f'<line x1="{left}" y1="{top}" x2="{left}" y2="{top + plot_h}" stroke="#45475a"/>',
    ]
    for i, item in enumerate(data):
        x = left + i * gap + (gap - bar_w) / 2
        value = float(item["predicted_p99_ns"])
        h = plot_h * value / max_v
        y = top + plot_h - h
        color = "#f38ba8" if item["action"] == "observed" else "#89b4fa"
        label = str(item["action"]).replace(" ", "\n")[:22]
        parts.extend([
            f'<rect x="{x:.2f}" y="{y:.2f}" width="{bar_w:.2f}" height="{h:.2f}" rx="3" fill="{color}"/>',
            f'<text x="{x + bar_w / 2:.2f}" y="{y - 7:.2f}" fill="#cdd6f4" font-family="Arial" font-size="10" text-anchor="middle">{int(value)}</text>',
            f'<text x="{x + bar_w / 2:.2f}" y="{top + plot_h + 20}" fill="#a6adc8" font-family="Arial" font-size="9" text-anchor="middle">{label}</text>',
        ])
    parts.append("</svg>")
    path.write_text("\n".join(parts), encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--run-id", type=int, required=True)
    parser.add_argument("--db", default="latency.db")
    parser.add_argument("--out-dir", default=".")
    args = parser.parse_args()

    out = Path(args.out_dir)
    out.mkdir(parents=True, exist_ok=True)
    db = sqlite3.connect(args.db)
    db.row_factory = sqlite3.Row
    try:
        data = counterfactuals(db, args.run_id)
    finally:
        db.close()

    stem = f"counterfactual_{args.run_id}"
    write_csv(out / f"{stem}.csv", data)
    write_md(out / f"{stem}.md", args.run_id, data)
    write_svg(out / f"{stem}.svg", data)
    print(f"Wrote {stem}.csv/.md/.svg to {out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

