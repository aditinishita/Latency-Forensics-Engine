#pragma once
#include "CpuPinning.hpp"
#include <cstdint>

namespace runtime {

struct ThreadAffinityConfig {
    int core = -1;
    int numa_node = -1;
    bool isolate = false;
};

struct ThreadAffinityTelemetry {
    bool requested = false;
    bool pinned = false;
    int core = -1;
    int numa_node = -1;
    bool isolation_requested = false;
};

class ThreadAffinity {
public:
    static ThreadAffinityTelemetry apply(const ThreadAffinityConfig& cfg) {
        ThreadAffinityTelemetry t{};
        t.requested = cfg.core >= 0 || cfg.numa_node >= 0 || cfg.isolate;
        t.core = cfg.core;
        t.numa_node = cfg.numa_node;
        t.isolation_requested = cfg.isolate;
        if (cfg.core >= 0) {
            CpuPinningResult r = CpuPinning::pin_current_thread(cfg.core);
            t.pinned = r.pinned;
        }
        return t;
    }
};

}
