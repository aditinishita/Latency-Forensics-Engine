#pragma once
#include "../engine/core/timing.h"
#include "../engine/perf/AllocationTracker.hpp"
#include <cstdint>

namespace strategy {

enum class SandboxStatus : uint8_t {
    Accepted,
    Timeout,
    AllocationViolation,
    ExceptionViolation,
};

struct SandboxResult {
    SandboxStatus status = SandboxStatus::Accepted;
    uint64_t latency_ns = 0;
    uint64_t allocations = 0;
};

class StrategySandbox {
public:
    explicit StrategySandbox(uint64_t budget_ns = 500) : budget_ns_(budget_ns) {}

    template <typename StrategyFn>
    SandboxResult run(StrategyFn&& strategy, double tsc_ghz) const {
        SandboxResult result{};
        perf::AllocationTracker::start_measured_path();
        const uint64_t start = tsc_now();
#if defined(__cpp_exceptions)
        try {
            strategy();
        } catch (...) {
            result.status = SandboxStatus::ExceptionViolation;
        }
#else
        strategy();
#endif
        const uint64_t end = tsc_now();
        perf::AllocationTracker::stop_measured_path();
        result.latency_ns = static_cast<uint64_t>((end - start) / tsc_ghz);
        result.allocations = perf::AllocationTracker::allocations();
        if (result.allocations != 0) result.status = SandboxStatus::AllocationViolation;
        else if (result.latency_ns > budget_ns_) result.status = SandboxStatus::Timeout;
        return result;
    }

private:
    uint64_t budget_ns_ = 500;
};

}
