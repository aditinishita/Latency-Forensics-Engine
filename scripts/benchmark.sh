#!/usr/bin/env bash

set -euo pipefail

GREEN='\033[0;32m'
YELLOW='\033[1;33m'
RED='\033[0;31m'
NC='\033[0m'

BASE_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BIN="$BASE_DIR/build/bin/experiment_runner"

if [ ! -x "$BIN" ]; then
    echo -e "${RED}ERROR: Engine binary not found. Run ./scripts/bootstrap.sh first.${NC}"
    exit 1
fi

REGIME=${1:-normal}
RUNS=${2:-1}
NUM_ORDERS=${NUM_ORDERS:-1000000}

echo -e "${GREEN}=== Running Latency Benchmark: $REGIME ===${NC}"
cd "$BASE_DIR"

CMD=("$BIN" "--config-name" "cli_bench" "--regime" "$REGIME" "--sweep-policy" "canonical" "--runs" "$RUNS" "--num-orders" "$NUM_ORDERS")

if [ "$REGIME" = "flash_crash" ]; then
    CMD+=("--mode" "chaos")
elif [ "$REGIME" = "toxic_sweep" ]; then
    CMD+=("--mode" "venue" "--risk-enabled")
else
    CMD+=("--mode" "benchmark")
fi

if command -v numactl >/dev/null; then
    echo -e "${YELLOW}[PERF] Applying CPU and memory binding on NUMA node 0.${NC}"
    FINAL_CMD=("numactl" "--cpunodebind=0" "--membind=0" "${CMD[@]}")
else
    echo -e "${YELLOW}[WARN] numactl not found. Running without hardware isolation.${NC}"
    FINAL_CMD=("${CMD[@]}")
fi

echo -e "Executing: ${FINAL_CMD[*]}"
"${FINAL_CMD[@]}"

echo -e "${GREEN}Benchmark complete. Results stored in latency.db${NC}"
