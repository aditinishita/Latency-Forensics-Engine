#pragma once
#include "../engine/core/latency_record.h"
#include <cstdint>
#include <cstddef>



class SpikeDetector {
public:
    uint64_t threshold_tsc_;
    uint32_t sample_rate_;

    void init(uint64_t threshold_tsc, uint32_t sample_rate = 8) {
        threshold_tsc_ = threshold_tsc;
        sample_rate_   = sample_rate;
    }


    bool should_sample(size_t idx) const {
        return (idx % sample_rate_) == 0;
    }


    bool is_spike(uint64_t total_tsc) const {
        return total_tsc > threshold_tsc_;
    }


    static uint64_t compute_threshold(uint64_t p99_ns, double tsc_ghz, double multiplier = 2.0) {
        return (uint64_t)(p99_ns * tsc_ghz * multiplier);
    }


    static uint64_t default_threshold(double tsc_ghz) {
        return (uint64_t)(500.0 * tsc_ghz);
    }
};
