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
};

struct ExperimentResult {
    std::vector<int64_t> run_ids;
    double               median_p99_ns;
    double               stddev_p99_ns;
    double               snr;
    double               welch_p;
    bool                 significant;  // snr > 2.0 AND welch_p < 0.01
};

class ExperimentRunner {
public:
    Database& db_;
    double    tsc_ghz_;

    ExperimentRunner(Database& db, double tsc_ghz)
        : db_(db), tsc_ghz_(tsc_ghz) {}

    // Run a single experiment. Returns run_id stored in DB.
    int64_t run_single(const RunConfig& cfg);

    // Run an interleaved A/B experiment (2 warmup + 7 measurement runs).
    // Order: A B A B A B A. Never blocked AAAA BBBB.
    ExperimentResult run_ab(const RunConfig& a, const RunConfig& b);
};
