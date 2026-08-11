#pragma once
#if __has_include(<sqlite3.h>)
#  include <sqlite3.h>
#else
#  include "sqlite3_stub.h"
#endif
#include <string>
#include <cstdint>

struct RunRecord {
    int64_t     run_id;
    std::string config_name;
    std::string env_quality;
    std::string status;
    std::string fill_sha256;
    double      tsc_ghz;
    double      stability;
    uint64_t    created_at;
    uint32_t    num_orders;
    uint64_t    seed;
    double      cancel_ratio;
    double      price_stddev;
    std::string regime;
    std::string sweep_policy;
    std::string mode;
    std::string inject_failure = "none";
    uint32_t    regime_transitions = 0;
    uint32_t    risk_rejects = 0;
    uint32_t    risk_orders_checked = 0;
    uint32_t    risk_kill_rejects = 0;
    uint32_t    risk_fat_finger_rejects = 0;
    uint32_t    risk_notional_rejects = 0;
    uint32_t    risk_stp_rejects = 0;
    uint32_t    risk_collar_rejects = 0;
    uint32_t    risk_auction_halts = 0;
};

struct MetricRecord {
    int64_t  run_id;
    uint64_t throughput;
    uint64_t p50_ns, p90_ns, p99_ns, p999_ns, max_ns;
    uint64_t baseline_avg;
    double   overhead_pct;
    uint64_t q_p99_ns, m_p99_ns, pub_p99_ns;
};


struct SpikeRecord {
    int64_t     run_id;
    uint64_t    order_id;
    uint64_t    total_ns;
    uint64_t    queue_wait_ns;
    uint64_t    match_ns;
    std::string spike_class;
    uint32_t    queue_depth;
    uint32_t    best_bid;
    uint32_t    best_ask;
    uint32_t    pool_remain;
};

struct IncidentFrameRecord {
    int64_t run_id;
    uint32_t incident_id;
    uint32_t order_index;
    uint64_t timestamp_ns;
    uint32_t best_bid;
    uint32_t best_ask;
    uint32_t spread_ticks;
    uint64_t bid_top_volume;
    uint64_t ask_top_volume;
    uint32_t bid_top_orders;
    uint32_t ask_top_orders;
    uint32_t node_pool_remaining;
    uint32_t risk_rejects;
    uint32_t risk_orders_checked;
    uint32_t risk_auction_halts;
    double queue_pressure;
    double queue_entropy;
    double heartbeat_wobble_ns;
    double system_lag;
    double mahalanobis_distance;
    double health_score;
    uint8_t prediction_regime;
    double horizon_seconds;
    double features[8];
    double attribution[8];
};



class Database {
public:
    sqlite3* db_;

    Database() : db_(nullptr) {}
    ~Database() { if (db_) close(); }

    bool open(const std::string& path);
    void close();
    void init_schema();

    int64_t insert_run(const RunRecord& r);
    void    update_run_status(int64_t id, const std::string& status);
    void    insert_metrics(const MetricRecord& m);
    void    insert_spike(const SpikeRecord& s);
    void    insert_incident_frame(const IncidentFrameRecord& frame);

    RunRecord    get_run(int64_t id);
    MetricRecord get_metrics(int64_t run_id);

    void insert_degradation_snapshot(int64_t run_id, uint32_t order_index,
                                     double mahalanobis_distance, double health_score,
                                     uint8_t regime, double horizon_seconds,
                                     const double* features, const double* attribution);

    void insert_degradation_event(int64_t run_id, uint32_t order_index, uint64_t timestamp_ns,
                                  uint8_t old_regime, uint8_t new_regime,
                                  double mahalanobis_distance, double health_score,
                                  const char* description);
};
