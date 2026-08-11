#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT}/build-cert"
PACKET_MESSAGES="${PACKET_MESSAGES:-10000000}"
REPLAY_MESSAGES="${REPLAY_MESSAGES:-100000000}"

cd "${ROOT}"

./scripts/capture_benchmark_machine.sh

cmake -S "${ROOT}" -B "${BUILD_DIR}" -DCMAKE_BUILD_TYPE=Release
cmake --build "${BUILD_DIR}" --target packet_boundary_bench latency_regression_checker market_replay_scale_bench recovery_protocol_test -j"$(nproc)"

"${BUILD_DIR}/tests/performance/packet_boundary_bench" "${PACKET_MESSAGES}"
"${BUILD_DIR}/ci/latency_regression_checker" \
  "${ROOT}/ci/baseline_latency.json" \
  "${ROOT}/artifacts/perf/packet_boundary_latency.csv" \
  "${ROOT}/artifacts/perf/latency_distribution_report.md"

"${BUILD_DIR}/tests/performance/market_replay_scale_bench" "${REPLAY_MESSAGES}"
"${BUILD_DIR}/tests/correctness/recovery_protocol_test"

./scripts/run_chaos_matrix.sh

if command -v perf >/dev/null; then
  ./scripts/generate_flamegraphs.sh 1000000 || true
else
  echo "perf not found; flamegraph artifact remains PENDING" >&2
fi

python3 scripts/generate_system_certification_report.py

echo "Certification complete:"
echo "  artifacts/certification/SYSTEM_CERTIFICATION_REPORT.md"
echo "  artifacts/certification/HFT_ENGINE_CERTIFICATION_REPORT.md"
