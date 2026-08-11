#pragma once

#include <cstdint>

#if defined(__linux__)
#include <pthread.h>
#include <sched.h>
#endif

namespace ultra {

struct CpuAffinityStatus {
    bool isolation_requested = true;
    bool pinned = false;
    int requested_cpu = -1;
    int current_cpu = -1;
    uint64_t scheduler_migrations = 0;
};

class CpuAffinity {
public:
    static CpuAffinityStatus pin_current_thread(int cpu) noexcept {
        CpuAffinityStatus status{};
        status.requested_cpu = cpu;
#if defined(__linux__)
        cpu_set_t set;
        CPU_ZERO(&set);
        CPU_SET(cpu, &set);
        status.pinned = pthread_setaffinity_np(pthread_self(), sizeof(set), &set) == 0;
        status.current_cpu = sched_getcpu();
#endif
        return status;
    }

    static void sample(CpuAffinityStatus& status) noexcept {
#if defined(__linux__)
        const int cpu = sched_getcpu();
        if (status.current_cpu != -1 && cpu != status.current_cpu) {
            ++status.scheduler_migrations;
        }
        status.current_cpu = cpu;
#endif
    }
};

}
