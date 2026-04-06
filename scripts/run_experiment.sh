#!/usr/bin/env bash
# run_experiment.sh — convenience wrapper for experiment_runner binary.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(dirname "$SCRIPT_DIR")"
BINARY="$REPO_ROOT/build/bin/experiment_runner"

if [ ! -f "$BINARY" ]; then
    echo "ERROR: Binary not found at $BINARY"
    echo "       Run scripts/build_release.sh first."
    exit 1
fi

# Default parameters (override via env or args)
SEED="${SEED:-42}"
NUM_ORDERS="${NUM_ORDERS:-2000000}"
CANCEL_RATIO="${CANCEL_RATIO:-0.2}"
CONFIG_NAME="${CONFIG_NAME:-baseline}"
CORE_ID="${CORE_ID:-2}"

echo "=== Running Experiment ==="
echo "  seed         = $SEED"
echo "  num_orders   = $NUM_ORDERS"
echo "  cancel_ratio = $CANCEL_RATIO"
echo "  config_name  = $CONFIG_NAME"
echo "  core_id      = $CORE_ID"

# Use numactl if available for NUMA binding
if command -v numactl &>/dev/null; then
    exec numactl --cpunodebind=0 --membind=0 \
        "$BINARY" \
        --seed "$SEED" \
        --num-orders "$NUM_ORDERS" \
        --cancel-ratio "$CANCEL_RATIO" \
        --config-name "$CONFIG_NAME" \
        --core-id "$CORE_ID" \
        "$@"
else
    exec "$BINARY" \
        --seed "$SEED" \
        --num-orders "$NUM_ORDERS" \
        --cancel-ratio "$CANCEL_RATIO" \
        --config-name "$CONFIG_NAME" \
        --core-id "$CORE_ID" \
        "$@"
fi
