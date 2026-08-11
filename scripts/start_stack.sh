#!/usr/bin/env bash

set -euo pipefail

GREEN='\033[0;32m'
YELLOW='\033[1;33m'
RED='\033[0;31m'
NC='\033[0m'

BASE_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

check_port() {
    local port="$1"
    if lsof -Pi :"$port" -sTCP:LISTEN -t >/dev/null ; then
        echo -e "${RED}ERROR: Port $port is already in use.${NC}"
        echo "Run ./scripts/stop_stack.sh to clear existing services."
        exit 1
    fi
}

require_path() {
    local path="$1"
    local hint="$2"
    if [ ! -e "$path" ]; then
        echo -e "${RED}ERROR: Missing $path.${NC}"
        echo "$hint"
        exit 1
    fi
}

cleanup() {
    echo -e "\n${YELLOW}[Shutdown] Stopping Latency Forensics stack...${NC}"
    kill "${BACKEND_PID:-}" "${FRONTEND_PID:-}" 2>/dev/null || true
    wait "${BACKEND_PID:-}" "${FRONTEND_PID:-}" 2>/dev/null || true
    echo -e "${GREEN}[Shutdown] Complete.${NC}"
}
trap cleanup SIGINT SIGTERM EXIT

echo -e "${GREEN}[Startup] Validating ports...${NC}"
check_port 8000
check_port 5173
require_path "$BASE_DIR/api/.venv/bin/activate" "Run ./scripts/bootstrap.sh first."
require_path "$BASE_DIR/frontend/node_modules" "Run ./scripts/bootstrap.sh first."

echo -e "${GREEN}[Startup] Starting API Backend (Port 8000)...${NC}"
cd "$BASE_DIR/api"
source .venv/bin/activate
DB_PATH="$BASE_DIR/latency.db" ENGINE_BIN="$BASE_DIR/build/bin/experiment_runner" PYTHONPATH="$BASE_DIR/api" \
    python3 -m uvicorn main:app --host 0.0.0.0 --port 8000 > backend.log 2>&1 &
BACKEND_PID=$!

echo -e "${GREEN}[Startup] Starting React Frontend (Port 5173)...${NC}"
cd "$BASE_DIR/frontend"
VITE_API_BASE="${VITE_API_BASE:-http://localhost:8000/api/v1}" npm run dev -- --host 0.0.0.0 --port 5173 > frontend.log 2>&1 &
FRONTEND_PID=$!

echo -e "${YELLOW}[Startup] Waiting for services to initialize...${NC}"
max_retries=15
count=0
while ! curl -fsS http://localhost:8000/health >/dev/null 2>&1 && [ "$count" -lt "$max_retries" ]; do
    sleep 1
    count=$((count + 1))
done
if [ "$count" -ge "$max_retries" ]; then
    echo -e "${RED}ERROR: API did not become healthy. See $BASE_DIR/api/backend.log${NC}"
    exit 1
fi

count=0
while ! curl -fsS http://localhost:5173 >/dev/null 2>&1 && [ "$count" -lt "$max_retries" ]; do
    sleep 1
    count=$((count + 1))
done
if [ "$count" -ge "$max_retries" ]; then
    echo -e "${RED}ERROR: Frontend did not become healthy. See $BASE_DIR/frontend/frontend.log${NC}"
    exit 1
fi

echo -e "================================================="
echo -e "[OK] ${GREEN}Latency Forensics Platform is LIVE${NC}"
echo -e "API Backend: ${YELLOW}http://localhost:8000${NC}"
echo -e "Frontend:    ${YELLOW}http://localhost:5173${NC}"
echo -e "Logs:        ${BASE_DIR}/api/backend.log, ${BASE_DIR}/frontend/frontend.log"
echo -e "Press Ctrl+C to gracefully stop all services."
echo -e "================================================="

wait
