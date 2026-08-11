
"""
Generate population stability artifacts across evidence databases.

Example:
  python3 scripts/population_stability_report.py \
    --population 56=evidence_latency.db \
    --population 112=evidence_latency_112.db \
    --out-dir artifacts/population_stability
"""

from __future__ import annotations

import argparse
import csv
import sqlite3
import sys
from pathlib import Path
from statistics import mean
from typing import Any

SCRIPT_DIR = Path(__file__).resolve().parent
sys.path.insert(0, str(SCRIPT_DIR))

import degradation_evidence_report as evidence


def parse_population(value: str) -> tuple[str, Path]:
    if "=" not in value:
        raise argparse.ArgumentTypeError("population must be LABEL=DB_PATH")
    label, db_path = value.split("=", 1)
    return label, Path(db_path)


def summarize(label: str, db_path: Path) -> dict[str, Any]:
    db = sqlite3.connect(db_path)
    db.row_factory = sqlite3.Row
    try:
        runs = evidence.all_runs(db)
        evaluations = [evidence.evaluate_run(db, run) for run in runs]
        events = evidence.calibration_events(db)
        leads_ms = [ev["lead_seconds"] * 1000.0 for ev in evaluations if ev["lead_seconds"] > 0]
        ci_rows = evidence.confidence_interval_summary(db)
        intervention_rows = evidence.intervention_accuracy(db)
    finally:
        db.close()

    ci_by_metric = {row["metric"]: row for row in ci_rows}
    ece = ci_by_metric.get("ece", {})
    brier = ci_by_metric.get("brier_score", {})
    lead = ci_by_metric.get("overall_mean_lead_time", {})
    prediction_errors = [
        float(row["prediction_error_pct"])
        for row in intervention_rows
        if row["prediction_error_pct"] != "NEEDS_PAIR"
    ]
    err_est, err_low, err_high = evidence.bootstrap_stat(prediction_errors, mean)
    return {
        "population": label,
        "runs": len(runs),
        "warnings": len(events),
        "lead_samples": len(leads_ms),
        "ece": ece.get("estimate", 0.0),
        "ece_ci_low": ece.get("ci_low", 0.0),
        "ece_ci_high": ece.get("ci_high", 0.0),
        "ece_ci_width": round(float(ece.get("ci_high", 0.0)) - float(ece.get("ci_low", 0.0)), 6),
        "brier_score": brier.get("estimate", 0.0),
        "brier_ci_low": brier.get("ci_low", 0.0),
        "brier_ci_high": brier.get("ci_high", 0.0),
        "brier_ci_width": round(float(brier.get("ci_high", 0.0)) - float(brier.get("ci_low", 0.0)), 6),
        "mean_lead_ms": round(mean(leads_ms), 6) if leads_ms else 0.0,
        "mean_lead_ci_low": lead.get("ci_low", 0.0),
        "mean_lead_ci_high": lead.get("ci_high", 0.0),
        "mean_lead_ci_width": round(float(lead.get("ci_high", 0.0)) - float(lead.get("ci_low", 0.0)), 6),
        "counterfactual_error_samples": len(prediction_errors),
        "mean_counterfactual_error_pct": round(err_est, 6),
        "counterfactual_error_ci_low": round(err_low, 6),
        "counterfactual_error_ci_high": round(err_high, 6),
        "counterfactual_error_ci_width": round(err_high - err_low, 6),
    }


def write_csv(path: Path, rows: list[dict[str, Any]]) -> None:
    with path.open("w", newline="", encoding="utf-8") as fh:
        writer = csv.DictWriter(fh, fieldnames=list(rows[0].keys()))
        writer.writeheader()
        writer.writerows(rows)


def write_md(path: Path, rows: list[dict[str, Any]]) -> None:
    fields = list(rows[0].keys())
    lines = [
        "# Population Stability",
        "",
        "| " + " | ".join(fields) + " |",
        "| " + " | ".join(["---"] * len(fields)) + " |",
    ]
    for row in rows:
        lines.append("| " + " | ".join(str(row[f]) for f in fields) + " |")
    lines.extend([
        "",
        "Interpretation:",
        "- CI width should contract as run population grows.",
        "- Stable point estimates across 112/224/448 runs are stronger evidence than a single large run.",
        "",
    ])
    path.write_text("\n".join(lines), encoding="utf-8")


def write_svg(path: Path, rows: list[dict[str, Any]]) -> None:
    width, height = 920, 520
    left, right, top, bottom = 78, 34, 46, 76
    plot_w = width - left - right
    plot_h = height - top - bottom
    metrics = [
        ("ece", "#89b4fa"),
        ("brier_score", "#a6e3a1"),
        ("mean_lead_ms", "#f9e2af"),
        ("mean_counterfactual_error_pct", "#f38ba8"),
    ]
    max_v = max(float(row[m]) for row in rows for m, _ in metrics)
    max_v = max(max_v, 1.0)
    x_gap = plot_w / max(len(rows) - 1, 1)
    parts = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" viewBox="0 0 {width} {height}">',
        '<rect width="100%" height="100%" fill="#181825"/>',
        f'<text x="{left}" y="28" fill="#cdd6f4" font-family="Arial" font-size="18" font-weight="700">Population Stability</text>',
        f'<line x1="{left}" y1="{top + plot_h}" x2="{left + plot_w}" y2="{top + plot_h}" stroke="#45475a"/>',
        f'<line x1="{left}" y1="{top}" x2="{left}" y2="{top + plot_h}" stroke="#45475a"/>',
    ]
    for metric, color in metrics:
        points = []
        for i, row in enumerate(rows):
            x = left + i * x_gap
            y = top + plot_h - (float(row[metric]) / max_v) * plot_h
            points.append((x, y))
            parts.append(f'<circle cx="{x:.2f}" cy="{y:.2f}" r="5" fill="{color}"/>')
            parts.append(f'<text x="{x:.2f}" y="{top + plot_h + 22}" fill="#a6adc8" font-family="Arial" font-size="10" text-anchor="middle">{row["population"]}</text>')
        polyline = " ".join(f"{x:.2f},{y:.2f}" for x, y in points)
        parts.append(f'<polyline points="{polyline}" fill="none" stroke="{color}" stroke-width="2"/>')
    legend_x = left + plot_w - 180
    for idx, (metric, color) in enumerate(metrics):
        y = top + 18 + idx * 22
        parts.append(f'<rect x="{legend_x}" y="{y - 10}" width="12" height="12" fill="{color}"/>')
        parts.append(f'<text x="{legend_x + 18}" y="{y}" fill="#cdd6f4" font-family="Arial" font-size="12">{metric}</text>')
    parts.append("</svg>")
    path.write_text("\n".join(parts), encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--population", action="append", type=parse_population, required=True)
    parser.add_argument("--out-dir", default="artifacts/population_stability")
    args = parser.parse_args()

    out = Path(args.out_dir)
    out.mkdir(parents=True, exist_ok=True)
    rows = [summarize(label, path) for label, path in args.population]
    rows.sort(key=lambda row: int("".join(ch for ch in str(row["population"]) if ch.isdigit()) or 0))
    write_csv(out / "population_stability.csv", rows)
    write_md(out / "population_stability.md", rows)
    write_svg(out / "population_stability.svg", rows)
    print(f"Wrote population stability artifacts to {out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
