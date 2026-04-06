#pragma once
#include "../engine/core/latency_record.h"
#include "post_processor.h"
#include <cstdint>

// SpikeClass: causal category assigned to each SpikeEvent.
// Rules applied in priority order — first matching rule wins.
enum class SpikeClass : uint8_t {
    OS_INTERFERENCE = 0,  // OS scheduler interrupted the engine thread
    QUEUE_BACKLOG   = 1,  // too many orders arrived simultaneously
    MATCH_PATHOLOGY = 2,  // order book level sweep was slow
    ALLOCATOR_STALL = 3,  // memory pool nearly exhausted (highest priority)
    UNKNOWN         = 4   // does not match any known pattern
};

struct ClassifiedSpike {
    SpikeEvent event;
    SpikeClass cls;
};

class SpikeClassifier {
public:
    double tsc_ghz_;

    void init(double tsc_ghz) { tsc_ghz_ = tsc_ghz; }

    SpikeClass classify(const SpikeEvent& e, const LatencyStats& stats) const {
        uint64_t p99q   = (uint64_t)(stats.p99_queue_ns * tsc_ghz_);
        uint64_t p99m   = (uint64_t)(stats.p99_match_ns * tsc_ghz_);
        uint64_t ten_us = (uint64_t)(10000.0 * tsc_ghz_);

        // Rule 1 (highest priority): pool nearly empty
        if (e.node_pool_remaining < 1000)
            return SpikeClass::ALLOCATOR_STALL;

        // Rule 2: OS preempted — total > 10µs, no queue backlog
        if (e.total_latency_tsc > ten_us &&
            e.queue_depth_at_spike == 0 &&
            e.queue_wait_tsc < p99q)
            return SpikeClass::OS_INTERFERENCE;

        // Rule 3: queue was backed up
        if (e.queue_wait_tsc > p99q * 3 &&
            e.queue_depth_at_spike > 0)
            return SpikeClass::QUEUE_BACKLOG;

        // Rule 4: matching sweep was slow
        if (e.match_latency_tsc > p99m * 3 &&
            e.queue_wait_tsc <= p99q * 2)
            return SpikeClass::MATCH_PATHOLOGY;

        return SpikeClass::UNKNOWN;
    }

    void classify_all(SpikeEvent* spikes, uint32_t count,
                      const LatencyStats& stats, ClassifiedSpike* out) const {
        for (uint32_t i = 0; i < count; i++) {
            out[i].event = spikes[i];
            out[i].cls   = classify(spikes[i], stats);
        }
    }
};
