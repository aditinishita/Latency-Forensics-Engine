#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
MESSAGES="${1:-10000000}"
BUILD_DIR="${ROOT}/build"

cmake -S "${ROOT}" -B "${BUILD_DIR}" -DCMAKE_BUILD_TYPE=Release
cmake --build "${BUILD_DIR}" --target packet_boundary_bench -j"$(nproc)"

"${BUILD_DIR}/tests/performance/packet_boundary_bench" "${MESSAGES}"

echo "Wrote artifacts/perf/packet_boundary_latency.md"
echo "Wrote artifacts/perf/packet_boundary_latency.csv"
echo "Wrote artifacts/perf/latency_histogram.svg"
