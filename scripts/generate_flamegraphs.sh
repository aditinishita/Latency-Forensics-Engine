#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT}/build"
OUT_DIR="${ROOT}/artifacts/perf"
MESSAGES="${1:-1000000}"
FLAMEGRAPH_DIR="${FLAMEGRAPH_DIR:-${ROOT}/FlameGraph}"
mkdir -p "${OUT_DIR}"

cmake -S "${ROOT}" -B "${BUILD_DIR}" -DCMAKE_BUILD_TYPE=Release
cmake --build "${BUILD_DIR}" --target packet_boundary_bench -j"$(nproc)"

perf record -F 997 -g --call-graph dwarf -o "${OUT_DIR}/perf_baseline.data" \
  "${BUILD_DIR}/tests/performance/packet_boundary_bench" "${MESSAGES}"

perf script -i "${OUT_DIR}/perf_baseline.data" > "${OUT_DIR}/perf_baseline.script"

if [ -x "${FLAMEGRAPH_DIR}/stackcollapse-perf.pl" ] && [ -x "${FLAMEGRAPH_DIR}/flamegraph.pl" ]; then
  "${FLAMEGRAPH_DIR}/stackcollapse-perf.pl" "${OUT_DIR}/perf_baseline.script" > "${OUT_DIR}/perf_baseline.folded"
  "${FLAMEGRAPH_DIR}/flamegraph.pl" "${OUT_DIR}/perf_baseline.folded" > "${OUT_DIR}/flamegraph_baseline.svg"
else
  echo "Install FlameGraph or set FLAMEGRAPH_DIR to generate SVG." >&2
fi

cat > "${OUT_DIR}/cache_profile.md" <<REPORT

Generated from perf samples:

- Input: packet boundary benchmark
- Messages: ${MESSAGES}
- perf data: artifacts/perf/perf_baseline.data
- flamegraph: artifacts/perf/flamegraph_baseline.svg

Use this artifact to compare hot-path share before and after book/risk optimizations.
REPORT

echo "Wrote ${OUT_DIR}/cache_profile.md"
