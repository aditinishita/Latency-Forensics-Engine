#!/bin/bash

BASE_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

echo "=== Resetting Latency Forensics Environment ==="

echo "1. Stopping services..."
bash "$BASE_DIR/scripts/stop_stack.sh"

echo "2. Deleting database..."
rm -f "$BASE_DIR/latency.db"*
echo "Database removed."

echo "3. Cleaning Python cache..."
find "$BASE_DIR" -type d -name "__pycache__" -exec rm -rf {} + 2>/dev/null
echo "Cache cleared."

echo "=== Reset Complete ==="
