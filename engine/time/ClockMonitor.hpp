#pragma once
#include "../core/timing.h"
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <ctime>

namespace time_sync {

struct ClockSample {
    uint64_t tsc = 0;
    uint64_t monotonic_ns = 0;
    int64_t ptp_offset_ns = 0;
    double drift_ppm = 0.0;
    uint64_t uncertainty_ns = 0;
    bool valid = true;
};

class ClockMonitor {
public:
    ClockSample sample(int64_t ptp_offset_ns = 0) {
        ClockSample s{};
        s.tsc = tsc_now();
        s.monotonic_ns = monotonic_now_ns();
        s.ptp_offset_ns = ptp_offset_ns;
        if (last_.monotonic_ns != 0) {
            const double dt_ns = static_cast<double>(s.monotonic_ns - last_.monotonic_ns);
            const double dt_tsc_ns = static_cast<double>(s.tsc - last_.tsc) / tsc_ghz_;
            if (dt_ns > 0.0) s.drift_ppm = 1e6 * (dt_tsc_ns - dt_ns) / dt_ns;
            s.valid = std::fabs(s.drift_ppm) <= max_drift_ppm_ &&
                      std::llabs(s.ptp_offset_ns) <= static_cast<long long>(max_ptp_offset_ns_);
        }
        s.uncertainty_ns = static_cast<uint64_t>(std::fabs(s.ptp_offset_ns)) + 50;
        last_ = s;
        return s;
    }

    void set_tsc_ghz(double ghz) { tsc_ghz_ = ghz > 0.0 ? ghz : 1.0; }
    void set_limits(double max_drift_ppm, uint64_t max_ptp_offset_ns) {
        max_drift_ppm_ = max_drift_ppm;
        max_ptp_offset_ns_ = max_ptp_offset_ns;
    }

private:
    static uint64_t monotonic_now_ns() {
        timespec ts{};
        clock_gettime(CLOCK_MONOTONIC, &ts);
        return static_cast<uint64_t>(ts.tv_sec) * 1000000000ull + static_cast<uint64_t>(ts.tv_nsec);
    }

    double tsc_ghz_ = 1.0;
    double max_drift_ppm_ = 50.0;
    uint64_t max_ptp_offset_ns_ = 1000;
    ClockSample last_{};
};

}
