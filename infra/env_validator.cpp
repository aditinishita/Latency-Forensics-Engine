#include "env_validator.h"
#include "../engine/core/timing.h"
#include <fstream>
#include <sstream>
#include <cstring>

std::string EnvValidator::read_sysfs(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open()) return "";
    std::ostringstream ss;
    ss << f.rdbuf();
    std::string s = ss.str();
    // trim trailing newline
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' '))
        s.pop_back();
    return s;
}

bool EnvValidator::file_contains(const std::string& path, const std::string& substr) {
    std::string content = read_sysfs(path);
    return content.find(substr) != std::string::npos;
}

EnvReport EnvValidator::validate(int core_id) {
    EnvReport report{};
    report.target_core   = core_id;
    report.invariant_tsc = check_invariant_tsc();

    // CPU frequency governor
    std::string gov_path = "/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor";
    report.freq_governor = read_sysfs(gov_path);

    // Intel turbo state
    std::string turbo_path = "/sys/devices/system/cpu/intel_pstate/no_turbo";
    std::string turbo_val  = read_sysfs(turbo_path);
    report.turbo_off = (turbo_val == "1");

    // Core isolation
    std::string isolated = read_sysfs("/sys/devices/system/cpu/isolated");
    report.core_isolated = isolated.find(std::to_string(core_id)) != std::string::npos;

    // Transparent huge pages
    report.thp_disabled = file_contains(
        "/sys/kernel/mm/transparent_hugepage/enabled", "[never]");

    // NUMA binding: check if numactl is active (simplified check)
    report.numa_bound = true; // assume bound; caller should use numactl

    // Determine overall quality
    bool all_ok = report.invariant_tsc
               && (report.freq_governor == "performance")
               && report.turbo_off
               && report.core_isolated
               && report.thp_disabled;

    report.quality = all_ok ? EnvQuality::CONTROLLED : EnvQuality::DEGRADED;
    return report;
}
