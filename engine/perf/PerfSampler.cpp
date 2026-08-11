#include "HardwareCounter.hpp"

#if defined(__linux__)
#include <asm/unistd.h>
#include <linux/perf_event.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <cstring>

namespace {
int open_counter(perf::CounterKind kind) {
    perf_event_attr attr{};
    attr.size = sizeof(attr);
    attr.disabled = 0;
    attr.exclude_kernel = 0;
    attr.exclude_hv = 1;

    switch (kind) {
        case perf::CounterKind::Cycles:
            attr.type = PERF_TYPE_HARDWARE;
            attr.config = PERF_COUNT_HW_CPU_CYCLES;
            break;
        case perf::CounterKind::Instructions:
            attr.type = PERF_TYPE_HARDWARE;
            attr.config = PERF_COUNT_HW_INSTRUCTIONS;
            break;
        case perf::CounterKind::CacheMisses:
            attr.type = PERF_TYPE_HARDWARE;
            attr.config = PERF_COUNT_HW_CACHE_MISSES;
            break;
        case perf::CounterKind::BranchMisses:
            attr.type = PERF_TYPE_HARDWARE;
            attr.config = PERF_COUNT_HW_BRANCH_MISSES;
            break;
        case perf::CounterKind::ContextSwitches:
            attr.type = PERF_TYPE_SOFTWARE;
            attr.config = PERF_COUNT_SW_CONTEXT_SWITCHES;
            break;
        case perf::CounterKind::PageFaults:
            attr.type = PERF_TYPE_SOFTWARE;
            attr.config = PERF_COUNT_SW_PAGE_FAULTS;
            break;
        case perf::CounterKind::NumaMigrations:
            attr.type = PERF_TYPE_SOFTWARE;
            attr.config = PERF_COUNT_SW_CPU_MIGRATIONS;
            break;
    }

    return static_cast<int>(syscall(__NR_perf_event_open, &attr, 0, -1, -1, 0));
}
}
#endif

namespace perf {

HardwareCounter::~HardwareCounter() {
    close();
}

HardwareCounter::HardwareCounter(HardwareCounter&& other) noexcept
    : kind_(other.kind_), fd_(other.fd_) {
    other.fd_ = -1;
}

HardwareCounter& HardwareCounter::operator=(HardwareCounter&& other) noexcept {
    if (this != &other) {
        close();
        kind_ = other.kind_;
        fd_ = other.fd_;
        other.fd_ = -1;
    }
    return *this;
}

bool HardwareCounter::open() {
#if defined(__linux__)
    close();
    fd_ = open_counter(kind_);
    return fd_ >= 0;
#else
    return false;
#endif
}

uint64_t HardwareCounter::read() const {
#if defined(__linux__)
    if (fd_ < 0) return 0;
    uint64_t value = 0;
    ssize_t bytes = ::read(fd_, &value, sizeof(value));
    return bytes == sizeof(value) ? value : 0;
#else
    return 0;
#endif
}

void HardwareCounter::close() {
#if defined(__linux__)
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
#else
    fd_ = -1;
#endif
}

bool PerfSampler::open() {
    bool ok = true;
    ok = cycles_.open() && ok;
    ok = instructions_.open() && ok;
    ok = cache_misses_.open() && ok;
    ok = branch_misses_.open() && ok;
    ok = context_switches_.open() && ok;
    ok = page_faults_.open() && ok;
    ok = numa_migrations_.open() && ok;
    return ok;
}

CpuTelemetry PerfSampler::sample() const {
    CpuTelemetry t{};
    t.cycles = cycles_.read();
    t.instructions = instructions_.read();
    t.cache_misses = cache_misses_.read();
    t.branch_misses = branch_misses_.read();
    t.context_switches = context_switches_.read();
    t.page_faults = page_faults_.read();
    t.numa_migrations = numa_migrations_.read();
    return t;
}

bool PerfSampler::enabled() const {
    return cycles_.enabled() || instructions_.enabled() || cache_misses_.enabled();
}

}
