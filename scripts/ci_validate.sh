#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

COMPOSE_PROJECT_NAME="${COMPOSE_PROJECT_NAME:-latency-forensics}"
NETWORK="${NETWORK:-${COMPOSE_PROJECT_NAME}_default}"
STRESS_CONCURRENT="${STRESS_CONCURRENT:-10}"
STRESS_SEQUENTIAL="${STRESS_SEQUENTIAL:-25}"
STRESS_ORDERS="${STRESS_ORDERS:-1500}"
STRESS_SETTLE_SECONDS="${STRESS_SETTLE_SECONDS:-45}"
RUN_BROWSER="${RUN_BROWSER:-1}"
RUN_SOAK="${RUN_SOAK:-0}"
SOAK_RUNS="${SOAK_RUNS:-100}"
SOAK_ORDERS="${SOAK_ORDERS:-1000}"

echo "[ci] building frontend"
(cd frontend && npm ci && npm run build)

if [[ "${SKIP_NATIVE_BUILD:-0}" != "1" ]]; then
  echo "[ci] building native runner"
  bash scripts/build_release.sh
fi

echo "[ci] starting docker compose stack"
COMPOSE_PROJECT_NAME="$COMPOSE_PROJECT_NAME" docker compose up -d --build

echo "[ci] waiting for backend/frontend health"
python scripts/wait_for_stack.py \
  --backend http://localhost:8000/health \
  --frontend http://localhost:5173 \
  --timeout 120

echo "[ci] running concurrency stress validator"
docker run --rm \
  --network "$NETWORK" \
  -v "$ROOT_DIR:/work" \
  -w /work \
  "${COMPOSE_PROJECT_NAME}-backend" \
  python scripts/stress_validate.py \
    --base-url http://backend:8000/api/v1 \
    --concurrent "$STRESS_CONCURRENT" \
    --sequential "$STRESS_SEQUENTIAL" \
    --orders "$STRESS_ORDERS" \
    --settle-seconds "$STRESS_SETTLE_SECONDS"

if [[ "$RUN_SOAK" == "1" ]]; then
  echo "[ci] running long-duration soak validator"
  python scripts/soak_validate.py \
    --base-url http://localhost:8000/api/v1 \
    --runs "$SOAK_RUNS" \
    --orders "$SOAK_ORDERS" \
    --docker-containers "${COMPOSE_PROJECT_NAME}-backend-1" "${COMPOSE_PROJECT_NAME}-frontend-1"
fi

if [[ "$RUN_BROWSER" == "1" ]]; then
  echo "[ci] installing Playwright Chromium and running browser regression"
  (cd frontend && npx playwright install chromium && npm run test:e2e)
fi

echo "[ci] validation complete"
