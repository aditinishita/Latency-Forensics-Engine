#pragma once
#include <string>

enum class EnvQuality {
    CONTROLLED, // all checks pass — results trustworthy
    DEGRADED    // one or more checks failed — results may be affected
};

struct EnvReport {
    bool        invariant_tsc;   // CPUID 0x80000007 bit 8 — hard failure if false
    std::string freq_governor;   // content of scaling_governor sysfs
    bool        turbo_off;       // no_turbo == 1
    bool        core_isolated;   // target core listed in /sys/devices/system/cpu/isolated
    bool        thp_disabled;    // transparent_hugepage/enabled contains [never]
    bool        numa_bound;      // numactl binding active
    EnvQuality  quality;         // CONTROLLED if all checks pass
    int         target_core;     // core ID that was checked
};

class EnvValidator {
public:
    EnvReport validate(int core_id = 2);

private:
    static std::string read_sysfs(const std::string& path);
    static bool        file_contains(const std::string& path, const std::string& substr);
};
