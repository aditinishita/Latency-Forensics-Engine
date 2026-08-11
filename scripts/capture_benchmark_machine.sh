#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="${ROOT}/artifacts/perf/benchmark_machine.md"
mkdir -p "$(dirname "${OUT}")"

cpu="$(lscpu | awk -F: '/Model name/ {gsub(/^[ \t]+/, "", $2); print $2; exit}')"
kernel="$(uname -sr)"
governor="$(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor 2>/dev/null || echo unknown)"
isolated="$(cat /sys/devices/system/cpu/isolated 2>/dev/null || echo none)"
turbo="unknown"
if [ -r /sys/devices/system/cpu/intel_pstate/no_turbo ]; then
  turbo="$(cat /sys/devices/system/cpu/intel_pstate/no_turbo)"
elif [ -r /sys/devices/system/cpu/cpufreq/boost ]; then
  turbo="$(cat /sys/devices/system/cpu/cpufreq/boost)"
fi
numa="$(numactl --hardware 2>/dev/null | awk '/available:/ {print $2 " nodes"; exit}' || echo unknown)"
compiler="$(gcc --version | head -1 2>/dev/null || clang --version | head -1 2>/dev/null || echo unknown)"

cat > "${OUT}" <<REPORT

| Field | Value |
|---|---|
| CPU | ${cpu:-unknown} |
| Kernel | ${kernel} |
| Governor | ${governor} |
| Isolated cores | ${isolated:-none} |
| Turbo / boost flag | ${turbo} |
| NUMA | ${numa} |
| Compiler | ${compiler} |
| Build flags | gcc/clang -O3 -march=native -fno-exceptions -fno-rtti -flto |

Latency claims in this repository should cite this file next to packet-boundary and replay artifacts.
REPORT

echo "Wrote ${OUT}"
