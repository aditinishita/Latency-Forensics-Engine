#!/usr/bin/env bash
# build_release.sh — CMake -O3 -march=native release build wrapper.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(dirname "$SCRIPT_DIR")"
BUILD_DIR="$REPO_ROOT/build"

echo "=== Building Latency Forensics Engine (Release) ==="
echo "  Repo : $REPO_ROOT"
echo "  Build: $BUILD_DIR"

mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"

cmake .. \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_CXX_FLAGS="-O3 -march=native -flto" \
    -DCMAKE_EXE_LINKER_FLAGS="-flto"

make -j"$(nproc)"

echo ""
echo "Build complete. Binary: $BUILD_DIR/bin/experiment_runner"
