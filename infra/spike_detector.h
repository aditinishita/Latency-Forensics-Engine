#pragma once
#include "../engine/core/latency_record.h"
#include <cstdint>
#include <cstddef>

// SpikeDetector: online threshold management helper.
// Separates threshold logic from RecordingProbe for testability.
class SpikeDetector {
public:
    uint64_t threshold_tsc_;
    uint32_t sample_rate_;   // check every Nth order (default 8)

    void init(uint64_t threshold_tsc, uint32_t sample_rate = 8) {
        threshold_tsc_ = threshold_tsc;
        sample_rate_   = sample_rate;
    }

    // Returns true if this order index should be checked for spikes
    bool should_sample(size_t idx) const {
        return (idx % sample_rate_) == 0;
    }

    // Returns true if this total latency constitutes a spike
    bool is_spike(uint64_t total_tsc) const {
        return total_tsc > threshold_tsc_;
    }

    // Compute spike threshold from prior run p99 and multiplier
    static uint64_t compute_threshold(uint64_t p99_ns, double tsc_ghz, double multiplier = 2.0) {
        return (uint64_t)(p99_ns * tsc_ghz * multiplier);
    }

    // Default threshold for first run: 500 ns
    static uint64_t default_threshold(double tsc_ghz) {
        return (uint64_t)(500.0 * tsc_ghz);
    }
};
