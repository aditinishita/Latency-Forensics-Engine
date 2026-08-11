#pragma once
#include <cstdint>

namespace perf {

struct CpuTelemetry {
    uint64_t cycles = 0;
    uint64_t instructions = 0;
    uint64_t cache_misses = 0;
    uint64_t branch_misses = 0;
    uint64_t context_switches = 0;
    uint64_t page_faults = 0;
    uint64_t numa_migrations = 0;

    double ipc() const {
        return cycles == 0 ? 0.0 : static_cast<double>(instructions) / static_cast<double>(cycles);
    }
};

struct CpuTelemetryDelta {
    CpuTelemetry before{};
    CpuTelemetry after{};

    CpuTelemetry diff() const {
        CpuTelemetry out{};
        out.cycles = after.cycles - before.cycles;
        out.instructions = after.instructions - before.instructions;
        out.cache_misses = after.cache_misses - before.cache_misses;
        out.branch_misses = after.branch_misses - before.branch_misses;
        out.context_switches = after.context_switches - before.context_switches;
        out.page_faults = after.page_faults - before.page_faults;
        out.numa_migrations = after.numa_migrations - before.numa_migrations;
        return out;
    }
};

}
