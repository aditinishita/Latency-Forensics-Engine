#!/usr/bin/env bash

set -euo pipefail

GREEN='\033[0;32m'
YELLOW='\033[1;33m'
RED='\033[0;31m'
NC='\033[0m'

BASE_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$BASE_DIR"

echo -e "${GREEN}=== 1. Environment Validation ===${NC}"

if [[ "$BASE_DIR" == /mnt/c/* ]]; then
    echo -e "${YELLOW}WARNING: Project is located on a Windows mount (/mnt/c).${NC}"
    echo -e "${YELLOW}For nanosecond-level accuracy, move it to ~/projects/latency-forensics.${NC}"
fi

DEPS=("cmake" "python3" "npm" "make" "numactl" "g++" "lsof" "curl")
for dep in "${DEPS[@]}"; do
    if ! command -v "$dep" >/dev/null 2>&1; then
        echo -e "${RED}ERROR: $dep is required but not installed.${NC}"
        echo "Please run: sudo apt install g++ cmake libsqlite3-dev libssl-dev python3 python3-pip python3-venv nodejs npm numactl lsof curl"
        exit 1
    fi
done

echo -e "${GREEN}=== 2. Creating API Virtual Environment ===${NC}"
cd "$BASE_DIR/api"
if [ ! -d ".venv" ]; then
    python3 -m venv .venv
fi
source .venv/bin/activate
python3 -m pip install --upgrade pip
python3 -m pip install -r requirements.txt

echo -e "${GREEN}=== 3. Installing Frontend Dependencies ===${NC}"
cd "$BASE_DIR/frontend"
if [ -f package-lock.json ]; then
    npm ci --no-audit --no-fund
else
    npm install --no-audit --no-fund
fi

echo -e "${GREEN}=== 4. Compiling C++ Microstructure Engine ===${NC}"
cd "$BASE_DIR"
mkdir -p build
cd build
cmake -DCMAKE_BUILD_TYPE=Release ..
make -j"$(nproc)"

echo -e "${GREEN}=== 5. Initializing Database ===${NC}"
cd "$BASE_DIR"
mkdir -p storage
source api/.venv/bin/activate
python3 - <<'PY'
import os
import sys

sys.path.append(os.path.join(os.getcwd(), "api"))
try:
    from db import get_db

    conn = get_db()
    conn.close()
    print("Database initialized successfully.")
except Exception as exc:
    print(f"Database init failed: {exc}", file=sys.stderr)
    raise SystemExit(1)
PY

echo -e "\n${GREEN}=== Bootstrap Complete ===${NC}"
echo "Quickstart commands:"
echo "  ./scripts/start_stack.sh"
echo "  ./scripts/healthcheck.sh"
echo "  ./scripts/benchmark.sh flash_crash 5"
