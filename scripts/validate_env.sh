#!/usr/bin/env bash
# validate_env.sh — pre-flight environment checks.
# Exits with non-zero if any hard requirement fails.

set -uo pipefail

PASS=0
FAIL=0
WARN=0
TARGET_CORE=${1:-2}

pass() { echo "[PASS] $1"; ((PASS++)); }
fail() { echo "[FAIL] $1"; ((FAIL++)); }
warn() { echo "[WARN] $1"; ((WARN++)); }

echo "=== Latency Forensics Environment Validation ==="
echo "Target core: $TARGET_CORE"
echo ""

# ── TSC invariance (hard requirement) ──
if grep -q "constant_tsc" /proc/cpuinfo && grep -q "nonstop_tsc" /proc/cpuinfo; then
    pass "TSC is invariant (constant_tsc + nonstop_tsc)"
else
    fail "TSC NOT invariant — timing unreliable. Check CPUID 0x80000007 bit 8."
fi

# ── CPU frequency governor ──
GOV_PATH="/sys/devices/system/cpu/cpu${TARGET_CORE}/cpufreq/scaling_governor"
if [ -f "$GOV_PATH" ]; then
    GOV=$(cat "$GOV_PATH")
    if [ "$GOV" = "performance" ]; then
        pass "CPU governor = performance"
    else
        warn "CPU governor = $GOV (expected 'performance'). Run env_setup.sh."
    fi
else
    warn "scaling_governor sysfs not found (may be OK on some systems)"
fi

# ── Intel turbo ──
TURBO_PATH="/sys/devices/system/cpu/intel_pstate/no_turbo"
if [ -f "$TURBO_PATH" ]; then
    TURBO=$(cat "$TURBO_PATH")
    if [ "$TURBO" = "1" ]; then
        pass "Intel turbo disabled (no_turbo=1)"
    else
        warn "Intel turbo is ON (no_turbo=0). Disable for stable measurements."
    fi
else
    warn "no_turbo sysfs not found (non-Intel CPU or different pstate driver)"
fi

# ── Core isolation ──
ISOLATED_PATH="/sys/devices/system/cpu/isolated"
if [ -f "$ISOLATED_PATH" ]; then
    ISOLATED=$(cat "$ISOLATED_PATH")
    if echo "$ISOLATED" | grep -qw "$TARGET_CORE"; then
        pass "Core $TARGET_CORE is isolated (isolcpus)"
    else
        warn "Core $TARGET_CORE NOT isolated. Add isolcpus=$TARGET_CORE to GRUB and reboot."
    fi
else
    warn "isolated sysfs not found — core isolation may not be active"
fi

# ── Transparent huge pages ──
THP_PATH="/sys/kernel/mm/transparent_hugepage/enabled"
if [ -f "$THP_PATH" ]; then
    THP=$(cat "$THP_PATH")
    if echo "$THP" | grep -q "\[never\]"; then
        pass "Transparent huge pages disabled"
    else
        warn "THP is not 'never': $THP. Run: echo never > $THP_PATH"
    fi
else
    warn "THP sysfs not found"
fi

# ── numactl available ──
if command -v numactl &>/dev/null; then
    pass "numactl available"
else
    warn "numactl not found. Install: sudo apt install numactl"
fi

# ── Required libraries ──
for lib in libsqlite3 libssl libcrypto; do
    if ldconfig -p 2>/dev/null | grep -q "$lib"; then
        pass "$lib found"
    else
        warn "$lib not found via ldconfig"
    fi
done

echo ""
echo "=== Summary ==="
echo "  PASS: $PASS"
echo "  WARN: $WARN"
echo "  FAIL: $FAIL"

if [ "$FAIL" -gt 0 ]; then
    echo "  env_quality=DEGRADED (hard failures present)"
    exit 1
elif [ "$WARN" -gt 0 ]; then
    echo "  env_quality=DEGRADED (warnings present — results may vary)"
    exit 0
else
    echo "  env_quality=CONTROLLED"
    exit 0
fi
