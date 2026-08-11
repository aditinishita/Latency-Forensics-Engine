#pragma once
#include "CpuTelemetry.hpp"
#include <cstdint>

namespace perf {

enum class CounterKind : uint8_t {
    Cycles,
    Instructions,
    CacheMisses,
    BranchMisses,
    ContextSwitches,
    PageFaults,
    NumaMigrations,
};

class HardwareCounter {
public:
    HardwareCounter() = default;
    explicit HardwareCounter(CounterKind kind) : kind_(kind) {}
    ~HardwareCounter();

    HardwareCounter(const HardwareCounter&) = delete;
    HardwareCounter& operator=(const HardwareCounter&) = delete;

    HardwareCounter(HardwareCounter&& other) noexcept;
    HardwareCounter& operator=(HardwareCounter&& other) noexcept;

    bool open();
    bool enabled() const { return fd_ >= 0; }
    uint64_t read() const;
    void close();
    CounterKind kind() const { return kind_; }

private:
    CounterKind kind_ = CounterKind::Cycles;
    int fd_ = -1;
};

class PerfSampler {
public:
    bool open();
    CpuTelemetry sample() const;
    bool enabled() const;

private:
    HardwareCounter cycles_{CounterKind::Cycles};
    HardwareCounter instructions_{CounterKind::Instructions};
    HardwareCounter cache_misses_{CounterKind::CacheMisses};
    HardwareCounter branch_misses_{CounterKind::BranchMisses};
    HardwareCounter context_switches_{CounterKind::ContextSwitches};
    HardwareCounter page_faults_{CounterKind::PageFaults};
    HardwareCounter numa_migrations_{CounterKind::NumaMigrations};
};

}
