#pragma once
#include <string>

enum class EnvQuality {
    CONTROLLED,
    DEGRADED
};

struct EnvReport {
    bool        invariant_tsc;
    std::string freq_governor;
    bool        turbo_off;
    bool        core_isolated;
    bool        thp_disabled;
    bool        numa_bound;
    EnvQuality  quality;
    int         target_core;
};

class EnvValidator {
public:
    EnvReport validate(int core_id = 2);

private:
    static std::string read_sysfs(const std::string& path);
    static bool        file_contains(const std::string& path, const std::string& substr);
};
