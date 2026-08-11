#pragma once
#include "../engine/matching_engine.h"
#include "../engine/order_generator.h"
#include "post_processor.h"
#include "spike_classifier.h"
#include "metrics_aggregator.h"
#include "binary_log.h"
#include "env_validator.h"
#include "../storage/db.h"
#include <vector>
#include <string>
#include <cmath>

struct RunConfig {
    uint64_t    seed          = 42;
    uint32_t    num_orders    = 2000000;
    double      cancel_ratio  = 0.20;
    double      price_stddev  = 50.0;
    uint32_t    mid_price     = 10000;
    uint32_t    min_price     = 8500;
    uint32_t    spike_sample  = 8;
    double      spike_mult    = 2.0;
    std::string config_name   = "baseline";
    int         core_id       = 2;
    uint32_t    warmups       = 1;
    uint32_t    runs          = 10;
    std::string sweep_policy  = "canonical";
    std::string regime        = "normal";
    std::string mode          = "benchmark";
    std::string inject_failure = "none";
    std::string env_quality   = "DEGRADED";
    std::string input_itch;
    std::string itch_symbol;
    bool        risk_enabled  = false;
    uint32_t    max_order_size = 10000;
    double      fat_finger_pct = 0.10;
    uint64_t    max_notional = 500000000ULL;
    bool        stp_enabled = false;
    uint32_t    collar_ticks = 100;
    uint32_t    auction_window = 10;
    double      auction_lvl_thresh = 5.0;
};

struct ExperimentResult {
    std::vector<int64_t> run_ids;
    double               median_p99_ns;
    double               stddev_p99_ns;
    double               snr;
    double               welch_p;
    bool                 significant;
};

class ExperimentRunner {
public:
    Database& db_;
    double    tsc_ghz_;

    ExperimentRunner(Database& db, double tsc_ghz)
        : db_(db), tsc_ghz_(tsc_ghz) {}


    int64_t run_single(const RunConfig& cfg);



    ExperimentResult run_ab(const RunConfig& a, const RunConfig& b);
};
