#pragma once
#include <cstdint>

// CalibratedClock: formalises TSC calibration as a class.
// 5-sample median against CLOCK_MONOTONIC_RAW.
// Rejects samples with >0.1% deviation from median.
class CalibratedClock {
public:
    double tsc_ghz_;  // calibrated result

    CalibratedClock() : tsc_ghz_(0.0) {}

    // Measures TSC frequency. Blocks ~500ms. Call once at startup.
    double measure_tsc_ghz();

    // Returns true if the measured frequency is plausible (1.0-6.0 GHz)
    bool is_valid() const {
        return tsc_ghz_ > 1.0 && tsc_ghz_ < 6.0;
    }
};
