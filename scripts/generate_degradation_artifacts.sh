#!/usr/bin/env bash
set -euo pipefail

DB="${1:-latency.db}"
OUT_DIR="${2:-.}"
COUNTERFACTUAL_RUN_ID="${3:-}"

PYTHON_BIN="${PYTHON:-python3}"

"$PYTHON_BIN" scripts/degradation_benchmark.py --db "$DB" --out-dir "$OUT_DIR"
"$PYTHON_BIN" scripts/degradation_evidence_report.py --db "$DB" --out-dir "$OUT_DIR"

if [[ -n "$COUNTERFACTUAL_RUN_ID" ]]; then
  "$PYTHON_BIN" scripts/degradation_counterfactual_replayer.py \
    --run-id "$COUNTERFACTUAL_RUN_ID" \
    --db "$DB" \
    --out-dir "$OUT_DIR"
fi

echo "Generated degradation evidence artifacts in $OUT_DIR"

