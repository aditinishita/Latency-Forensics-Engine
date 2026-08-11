#!/usr/bin/env bash

set -uo pipefail

GREEN='\033[0;32m'
YELLOW='\033[1;33m'
RED='\033[0;31m'
NC='\033[0m'

BASE_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
FAIL=0
WARN=0

ok() { echo -e "[$1] ${GREEN}OK${NC}    $2"; }
warn() { echo -e "[$1] ${YELLOW}WARN${NC}  $2"; WARN=$((WARN + 1)); }
fail() { echo -e "[$1] ${RED}FAIL${NC}  $2"; FAIL=$((FAIL + 1)); }

echo -e "${GREEN}=== System Healthcheck ===${NC}"

if [[ "$BASE_DIR" == /mnt/c/* ]]; then
    warn "ENV" "Running on /mnt/c; move to ~/projects/latency-forensics for benchmarks."
else
    ok "ENV" "Running on native Linux filesystem"
fi

BIN="$BASE_DIR/build/bin/experiment_runner"
if [ -x "$BIN" ]; then
    ok "ENGINE" "Engine binary exists and is executable"
else
    fail "ENGINE" "Engine binary missing; run ./scripts/bootstrap.sh"
fi

DB="$BASE_DIR/latency.db"
if [ -f "$DB" ] && [ -w "$DB" ]; then
    ok "DATABASE" "latency.db exists and is writable"
elif [ ! -f "$DB" ] && [ -w "$BASE_DIR" ]; then
    warn "DATABASE" "latency.db does not exist yet, but repo root is writable"
else
    fail "DATABASE" "Database path is not writable"
fi

if curl -fsS http://localhost:8000/health >/dev/null 2>&1; then
    ok "API" "Backend is responding on port 8000"
else
    fail "API" "Backend is down"
fi

if curl -fsS http://localhost:5173 >/dev/null 2>&1; then
    ok "FRONTEND" "React frontend is responding on port 5173"
else
    fail "FRONTEND" "Frontend is down"
fi

if command -v numactl >/dev/null; then
    ok "PERF" "numactl is installed for CPU pinning"
else
    warn "PERF" "numactl missing; benchmarks may have high jitter"
fi

echo -e "=========================="
if [ "$FAIL" -gt 0 ]; then
    echo -e "${RED}health=FAIL${NC} warnings=$WARN failures=$FAIL"
    exit 1
fi

echo -e "${GREEN}health=OK${NC} warnings=$WARN failures=0"
