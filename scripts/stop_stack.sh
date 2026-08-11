#!/usr/bin/env bash

set -euo pipefail

GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m'

echo -e "${YELLOW}Stopping Latency Forensics services...${NC}"

pkill -f "uvicorn main:app" || echo "Backend process not found."
pkill -f "vite" || echo "Frontend process not found."

kill_port() {
    local port="$1"
    local pids

    pids="$(lsof -t -i:"$port" 2>/dev/null || true)"
    if [ -n "$pids" ]; then
        echo -e "Cleaning up port $port (PID: $pids)..."
        kill $pids 2>/dev/null || true
        sleep 1
        pids="$(lsof -t -i:"$port" 2>/dev/null || true)"
        if [ -n "$pids" ]; then
            kill -9 $pids 2>/dev/null || true
        fi
    fi
}

kill_port 8000
kill_port 5173

echo -e "${GREEN}All services stopped and ports cleared.${NC}"
