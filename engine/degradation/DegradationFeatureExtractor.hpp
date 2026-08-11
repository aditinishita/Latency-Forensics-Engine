#pragma once
#include <vector>
#include <string>
#include "HeartbeatJitterTracker.hpp"
#include "QueuePressureTracker.hpp"


class FIFOOrderBook;

class DegradationFeatureExtractor {
private:
    double ack_latency_ewma_ = 250.0;
    double fill_latency_mean_ = 100.0;
    double fill_latency_var_ = 100.0;
    double cancel_latency_skew_ = 80.0;
    double sweep_depth_ewma_ = 0.5;
    double system_lag_ewma_ = 10.0;

    HeartbeatJitterTracker heartbeat_tracker_;
    QueuePressureTracker queue_tracker_;

public:
    void record_order(double ack_lat_ns, double match_lat_ns, bool is_cancel, bool is_fill,
                      uint32_t levels_traversed, uint64_t now_ns, const FIFOOrderBook& book,
                      const std::string& inject_failure, uint32_t order_index, uint32_t total_orders);

    void extract_features(double* out_features);
};
