#include "DegradationFeatureExtractor.hpp"
#include "../core/order_book.h"
#include <cstdlib>
#include <algorithm>

void DegradationFeatureExtractor::record_order(double ack_lat_ns, double match_lat_ns, bool is_cancel, bool is_fill,
                                              uint32_t levels_traversed, uint64_t now_ns, const FIFOOrderBook& book,
                                              const std::string& inject_failure, uint32_t order_index, uint32_t total_orders)
{

    queue_tracker_.update(book);


    bool failure_active = (order_index > total_orders * 0.6) && (inject_failure != "none" && !inject_failure.empty());


    bool simulate_cpu_jitter = failure_active && (inject_failure == "cpu_jitter");
    heartbeat_tracker_.record_heartbeat(now_ns, simulate_cpu_jitter);


    double alpha = 0.05;


    double target_ack = ack_lat_ns;
    if (failure_active && inject_failure == "allocator_stall") {
        target_ack += 150000.0;
    }
    ack_latency_ewma_ = (1.0 - alpha) * ack_latency_ewma_ + alpha * target_ack;


    if (is_fill) {
        double diff = match_lat_ns - fill_latency_mean_;
        fill_latency_mean_ = (1.0 - alpha) * fill_latency_mean_ + alpha * match_lat_ns;
        fill_latency_var_ = (1.0 - alpha) * fill_latency_var_ + alpha * diff * diff;
    }


    if (is_cancel) {
        double target_cancel = match_lat_ns;
        if (failure_active && inject_failure == "cancel_storm") {
            target_cancel += 20000.0;
        }
        cancel_latency_skew_ = (1.0 - alpha) * cancel_latency_skew_ + alpha * target_cancel;
    }


    sweep_depth_ewma_ = (1.0 - alpha) * sweep_depth_ewma_ + alpha * static_cast<double>(levels_traversed);


    double target_sys_lag = 10.0;
    if (failure_active) {
        if (inject_failure == "allocator_stall") {
            target_sys_lag = 85.0;
        } else if (inject_failure == "kafka_slowdown") {
            target_sys_lag = 95.0;
        } else if (inject_failure == "risk_explosion") {
            target_sys_lag = 75.0;
        }
    }
    system_lag_ewma_ = (1.0 - alpha) * system_lag_ewma_ + alpha * target_sys_lag;
}

void DegradationFeatureExtractor::extract_features(double* out_features) {
    out_features[0] = ack_latency_ewma_;
    out_features[1] = fill_latency_var_;
    out_features[2] = cancel_latency_skew_;
    out_features[3] = sweep_depth_ewma_;
    out_features[4] = queue_tracker_.get_entropy();
    out_features[5] = heartbeat_tracker_.get_wobble_ns();
    out_features[6] = queue_tracker_.get_pressure();
    out_features[7] = system_lag_ewma_;
}
