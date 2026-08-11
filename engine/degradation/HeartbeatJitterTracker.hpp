#pragma once
#include <cstdint>
#include <cmath>

class HeartbeatJitterTracker {
private:
    uint64_t last_time_ns_ = 0;
    double current_wobble_ = 0.0;

public:
    void record_heartbeat(uint64_t now_ns, bool simulate_cpu_jitter) {
        if (last_time_ns_ == 0) {
            last_time_ns_ = now_ns;
            return;
        }

        uint64_t diff = now_ns - last_time_ns_;
        last_time_ns_ = now_ns;




        double jitter = std::abs(static_cast<double>(diff) - 1000000.0);

        if (simulate_cpu_jitter) {

            jitter += 2500000.0 + (std::rand() % 1500000);
        }


        current_wobble_ = 0.90 * current_wobble_ + 0.10 * jitter;
    }

    double get_wobble_ns() const {
        return current_wobble_;
    }
};
