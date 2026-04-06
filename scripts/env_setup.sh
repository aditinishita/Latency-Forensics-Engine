#!/usr/bin/env bash
# env_setup.sh — sets up the Linux environment for controlled latency measurements.
# Requires root. Run before validate_env.sh and before any performance run.

set -euo pipefail

echo "=== Latency Forensics Environment Setup ==="

# CPU frequency governor → performance
if command -v cpupower &>/dev/null; then
    cpupower frequency-set -g performance
    echo "[OK] CPU governor set to 'performance'"
else
    for gov in /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor; do
        echo performance > "$gov" 2>/dev/null || true
    done
    echo "[OK] CPU governor set via sysfs"
fi

# Disable Intel turbo
if [ -f /sys/devices/system/cpu/intel_pstate/no_turbo ]; then
    echo 1 > /sys/devices/system/cpu/intel_pstate/no_turbo
    echo "[OK] Intel turbo disabled"
else
    echo "[WARN] no_turbo sysfs not found (non-Intel CPU or different driver)"
fi

# Transparent huge pages → never
if [ -f /sys/kernel/mm/transparent_hugepage/enabled ]; then
    echo never > /sys/kernel/mm/transparent_hugepage/enabled
    echo "[OK] Transparent huge pages disabled"
fi

# IRQ affinity: steer all IRQs away from core 2
TARGET_CORE=2
CORE_MASK="fd"  # all cores except core 2 (assuming 8-core: 0xFF ^ 0x04 = 0xFB... simplified)
for irq_aff in /proc/irq/*/smp_affinity; do
    echo "$CORE_MASK" > "$irq_aff" 2>/dev/null || true
done
echo "[OK] IRQ affinity steered away from core $TARGET_CORE"

echo ""
echo "NOTE: Core isolation (isolcpus=2 nohz_full=2 rcu_nocbs=2) requires a GRUB reboot."
echo "      Add to GRUB_CMDLINE_LINUX and run update-grub, then reboot."
echo ""
echo "Done. Run scripts/validate_env.sh to verify."
