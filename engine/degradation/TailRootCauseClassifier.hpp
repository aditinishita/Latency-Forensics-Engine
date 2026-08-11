#pragma once
#include "../perf/CpuTelemetry.hpp"
#include <cstdint>

namespace degradation {

enum class TailRootCause : uint8_t {
    CacheMissStorm,
    BranchMisprediction,
    LockContention,
    NumaRemoteAccess,
    KernelInterrupt,
    AllocationSpike,
    NetworkDisruption,
    Unknown,
};

struct TailRootCauseResult {
    TailRootCause cause = TailRootCause::Unknown;
    double cache_miss_probability = 0.0;
    double scheduler_probability = 0.0;
    double network_probability = 0.0;
    double unknown_probability = 1.0;
    const char* recommended_fix = "collect more telemetry";
};

class TailRootCauseClassifier {
public:
    TailRootCauseResult classify(const perf::CpuTelemetry& before,
                                 const perf::CpuTelemetry& after,
                                 uint64_t packet_gaps,
                                 uint64_t measured_allocations,
                                 bool numa_remote) const {
        perf::CpuTelemetry cpu{};
        cpu.cycles = after.cycles - before.cycles;
        cpu.instructions = after.instructions - before.instructions;
        cpu.cache_misses = after.cache_misses - before.cache_misses;
        cpu.branch_misses = after.branch_misses - before.branch_misses;
        cpu.context_switches = after.context_switches - before.context_switches;
        cpu.page_faults = after.page_faults - before.page_faults;
        cpu.numa_migrations = after.numa_migrations - before.numa_migrations;

        TailRootCauseResult out{};
        const double miss_pressure = ratio(cpu.cache_misses, cpu.instructions);
        const double branch_pressure = ratio(cpu.branch_misses, cpu.instructions);

        if (measured_allocations > 0) {
            out.cause = TailRootCause::AllocationSpike;
            out.unknown_probability = 0.05;
            out.recommended_fix = "move allocation to warmup or fixed-capacity pool";
        } else if (numa_remote || cpu.numa_migrations > 0) {
            out.cause = TailRootCause::NumaRemoteAccess;
            out.unknown_probability = 0.10;
            out.recommended_fix = "pin engine and allocate book state on local NUMA node";
        } else if (miss_pressure > 0.03) {
            out.cause = TailRootCause::CacheMissStorm;
            out.cache_miss_probability = 0.72;
            out.scheduler_probability = 0.15;
            out.network_probability = 0.08;
            out.unknown_probability = 0.05;
            out.recommended_fix = "align hot levels and reduce pointer chasing";
        } else if (branch_pressure > 0.02) {
            out.cause = TailRootCause::BranchMisprediction;
            out.unknown_probability = 0.20;
            out.recommended_fix = "split rare deep-sweep path from common path";
        } else if (cpu.context_switches > 0) {
            out.cause = TailRootCause::KernelInterrupt;
            out.scheduler_probability = 0.70;
            out.unknown_probability = 0.15;
            out.recommended_fix = "isolate core and move IRQs off engine CPU";
        } else if (packet_gaps > 0) {
            out.cause = TailRootCause::NetworkDisruption;
            out.network_probability = 0.80;
            out.unknown_probability = 0.10;
            out.recommended_fix = "enter feed recovery and replay missing sequence range";
        }
        return out;
    }

private:
    static double ratio(uint64_t numerator, uint64_t denominator) {
        return denominator == 0 ? 0.0 : static_cast<double>(numerator) / static_cast<double>(denominator);
    }
};

}
