#pragma once
#include <cstdint>
#include <ctime>
#include <immintrin.h>
#include <pthread.h>
#include <cpuid.h>

// Single source of truth for all TSC-related operations.
// Header-only. No .cpp needed. NEVER include non-hot-path code here.

__attribute__((always_inline))
static inline uint64_t tsc_now() noexcept {
    _mm_lfence();
    return __rdtsc();
}

static inline double calibrate_tsc_ghz() {
    double samples[5];
    for (int i = 0; i < 5; i++) {
        struct timespec t1, t2;
        uint64_t c1, c2;
        clock_gettime(CLOCK_MONOTONIC_RAW, &t1);
        c1 = tsc_now();
        volatile int x = 0;
        for (int j = 0; j < 50000000; j++) x++;
        c2 = tsc_now();
        clock_gettime(CLOCK_MONOTONIC_RAW, &t2);
        double ns = (t2.tv_sec - t1.tv_sec) * 1e9 + (t2.tv_nsec - t1.tv_nsec);
        samples[i] = (c2 - c1) / ns;
    }
    // bubble sort 5 elements, return median (index 2)
    for (int i = 0; i < 5; i++)
        for (int j = i + 1; j < 5; j++)
            if (samples[j] < samples[i]) {
                double tmp = samples[i];
                samples[i] = samples[j];
                samples[j] = tmp;
            }
    return samples[2];
}

static inline uint64_t tsc_to_ns(uint64_t ticks, double ghz) {
    return static_cast<uint64_t>(ticks / ghz);
}

static inline bool check_invariant_tsc() {
    uint32_t eax = 0, ebx = 0, ecx = 0, edx = 0;
    __cpuid(0x80000007, eax, ebx, ecx, edx);
    return (edx >> 8) & 1;
}

static inline void pin_thread_to_core(int core_id) {
    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);
    CPU_SET(core_id, &cpuset);
    pthread_setaffinity_np(pthread_self(), sizeof(cpu_set_t), &cpuset);
}
