#pragma once
#include <cstdint>

#if defined(__linux__)
#include <pthread.h>
#include <sched.h>
#endif

namespace runtime {

struct CpuPinningResult {
    bool pinned = false;
    int core = -1;
    int error = 0;
};

class CpuPinning {
public:
    static CpuPinningResult pin_current_thread(int core) {
        CpuPinningResult result{};
        result.core = core;
#if defined(__linux__)
        cpu_set_t set;
        CPU_ZERO(&set);
        CPU_SET(core, &set);
        result.error = pthread_setaffinity_np(pthread_self(), sizeof(set), &set);
        result.pinned = result.error == 0;
#else
        result.error = -1;
#endif
        return result;
    }
};

}
