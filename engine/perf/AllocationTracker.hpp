#pragma once
#include <atomic>
#include <cstddef>
#include <cstdlib>

namespace perf {

class AllocationTracker {
public:
    static void reset() {
        allocations_.store(0, std::memory_order_relaxed);
        bytes_.store(0, std::memory_order_relaxed);
    }

    static void start_measured_path() {
        reset();
        enabled_.store(true, std::memory_order_release);
    }

    static void stop_measured_path() {
        enabled_.store(false, std::memory_order_release);
    }

    static bool enabled() {
        return enabled_.load(std::memory_order_acquire);
    }

    static void record(std::size_t size) {
        if (!enabled()) return;
        allocations_.fetch_add(1, std::memory_order_relaxed);
        bytes_.fetch_add(size, std::memory_order_relaxed);
    }

    static uint64_t allocations() {
        return allocations_.load(std::memory_order_relaxed);
    }

    static uint64_t bytes() {
        return bytes_.load(std::memory_order_relaxed);
    }

private:
    inline static std::atomic<bool> enabled_{false};
    inline static std::atomic<uint64_t> allocations_{0};
    inline static std::atomic<uint64_t> bytes_{0};
};

}

#if defined(LATENCY_FORENSICS_DEFINE_ALLOCATION_OVERRIDES)
void* operator new(std::size_t size) {
    perf::AllocationTracker::record(size);
    if (void* p = std::malloc(size)) return p;
    std::abort();
}

void* operator new[](std::size_t size) {
    perf::AllocationTracker::record(size);
    if (void* p = std::malloc(size)) return p;
    std::abort();
}

void operator delete(void* p) noexcept {
    std::free(p);
}

void operator delete[](void* p) noexcept {
    std::free(p);
}

void operator delete(void* p, std::size_t) noexcept {
    std::free(p);
}

void operator delete[](void* p, std::size_t) noexcept {
    std::free(p);
}
#endif
