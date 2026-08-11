#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
MESSAGES="${1:-10000000}"
BUILD_DIR="${ROOT}/build"
BASELINE="${ROOT}/ci/baseline_latency.json"
CURRENT="${ROOT}/artifacts/perf/packet_boundary_latency.csv"
REPORT="${ROOT}/artifacts/perf/latency_distribution_report.md"

cmake -S "${ROOT}" -B "${BUILD_DIR}" -DCMAKE_BUILD_TYPE=Release
cmake --build "${BUILD_DIR}" --target packet_boundary_bench latency_regression_checker -j"$(nproc)"

"${BUILD_DIR}/tests/performance/packet_boundary_bench" "${MESSAGES}"
"${BUILD_DIR}/ci/latency_regression_checker" "${BASELINE}" "${CURRENT}" "${REPORT}"

echo "Wrote ${REPORT}"
