#!/usr/bin/env bash
set -euo pipefail

DB_PATH="${1:-evidence_latency.db}"
OUT_DIR="${2:-artifacts/degradation}"
ORDERS="${ORDERS:-80000}"
REPEATS="${REPEATS:-1}"
RUNNER="${RUNNER:-./build-docker/bin/experiment_runner}"

rm -f "$DB_PATH"
mkdir -p "$OUT_DIR"
: > "$OUT_DIR/evidence_runs.log"

run_case() {
  local name="$1"
  shift
  echo "=== CASE: $name ===" | tee -a "$OUT_DIR/evidence_runs.log"
  "$RUNNER" \
    --db-path "$DB_PATH" \
    --num-orders "$ORDERS" \
    --runs 1 \
    --warmups 0 \
    --core-id 2 \
    "$@" >> "$OUT_DIR/evidence_runs.log" 2>&1
}

for rep in $(seq 1 "$REPEATS"); do
  suffix="$(printf '%03d' "$rep")"

  run_case "cpu_jitter_${suffix}" \
    --regime normal \
    --inject-failure cpu_jitter \
    --config-name "cpu_jitter_drill_${suffix}"

  run_case "allocator_stall_${suffix}" \
    --regime normal \
    --inject-failure allocator_stall \
    --config-name "allocator_stall_drill_${suffix}"

  run_case "queue_saturation_${suffix}" \
    --regime liquidity_drought \
    --inject-failure queue_saturation \
    --config-name "queue_saturation_drill_${suffix}"

  run_case "risk_explosion_${suffix}" \
    --regime opening_burst \
    --inject-failure risk_explosion \
    --config-name "risk_explosion_drill_${suffix}" \
    --risk-enabled

  run_case "quote_stuffing_cancel_baseline_${suffix}" \
    --regime quote_stuffing \
    --inject-failure cancel_storm \
    --config-name "quote_stuffing_cancel_storm_baseline_${suffix}"

  run_case "quote_stuffing_cancel_mitigated_${suffix}" \
    --regime quote_stuffing \
    --inject-failure cancel_storm \
    --config-name "quote_stuffing_cancel_storm_mitigated_${suffix}" \
    --sweep-policy toxic_defense

  run_case "market_data_burst_${suffix}" \
    --regime flash_crash \
    --inject-failure kafka_slowdown \
    --config-name "kafka_slowdown_drill_${suffix}"
done

python3 scripts/degradation_benchmark.py --db "$DB_PATH" --out-dir "$OUT_DIR"
python3 scripts/degradation_evidence_report.py --db "$DB_PATH" --out-dir "$OUT_DIR"

counterfactual_run_id="$(sqlite3 "$DB_PATH" "select run_id from runs where config_name like 'quote_stuffing_cancel_storm_baseline%' order by run_id desc limit 1;")"
python3 scripts/degradation_counterfactual_replayer.py \
  --run-id "$counterfactual_run_id" \
  --db "$DB_PATH" \
  --out-dir "$OUT_DIR"

echo "Generated evidence artifacts in $OUT_DIR"
ls -1 "$OUT_DIR"
