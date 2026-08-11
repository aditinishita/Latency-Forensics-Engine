#include "infra/experiment_runner.h"
#include "infra/env_validator.h"
#include "engine/core/timing.h"
#include "storage/db.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

static void print_usage(const char* prog) {
    printf("Usage: %s [options]\n", prog);
    printf("  --seed N           PRNG seed (default 42)\n");
    printf("  --num-orders N     orders per run (default 2000000)\n");
    printf("  --cancel-ratio F   fraction of cancels (default 0.20)\n");
    printf("  --price-stddev F   price distribution sigma (default 50.0)\n");
    printf("  --config-name S    label for this run (default 'baseline')\n");
    printf("  --core-id N        CPU core to pin engine thread (default 2)\n");
    printf("  --db-path S        SQLite database path (default 'latency.db')\n");
    printf("  --runs N           number of measured runs (default 10)\n");
    printf("  --warmups N        number of warmup runs (default 1)\n");
    printf("  --sweep-policy S   canonical or toxic_defense (default 'canonical')\n");
    printf("  --input-itch S     SoupBinTCP-framed NASDAQ ITCH file to replay\n");
    printf("  --itch-symbol S    optional symbol filter for --input-itch, e.g. AAPL\n");
    printf("  --regime S         market regime: normal,mixed,adversarial,flash_crash,drought,\n");
    printf("                     quote_stuffing,toxic_sweep,cancel_storm,opening_burst\n");
    printf("  --ab               run A/B experiment with two configs\n");
    printf("  --config-b-name S  config B name (for --ab mode)\n");
    printf("  --cancel-ratio-b F cancel ratio for config B\n");
    printf("  --max-order-size N risk max order size (default 10000)\n");
    printf("  --fat-finger-pct F risk price deviation threshold (default 0.10)\n");
    printf("  --max-notional N   risk max notional (default 500000000)\n");
    printf("  --stp-enabled      enable self-trade prevention flag\n");
    printf("  --collar-ticks N   risk price collar ticks (default 100)\n");
    printf("  --auction-window N risk rolling window size (default 10)\n");
    printf("  --auction-lvl-thresh F risk sweep threshold (default 5.0)\n");
    printf("  --inject-failure S inject synthetic failure: none,cpu_jitter,allocator_stall,\n");
    printf("                     kafka_slowdown,risk_explosion,cancel_storm,queue_saturation\n");
    printf("  --help             show this help\n");
}

int main(int argc, char** argv) {

    uint64_t seed           = 42;
    uint32_t num_orders     = 2000000;
    double   cancel_ratio   = 0.20;
    double   price_stddev   = 50.0;
    const char* cfg_name    = "baseline";
    int      core_id        = 2;
    const char* db_path     = "latency.db";
    uint32_t runs           = 10;
    uint32_t warmups        = 1;
    const char* sweep_policy= "canonical";
    const char* regime      = "normal";
    const char* mode        = "benchmark";
    const char* input_itch  = "";
    const char* itch_symbol = "";
    bool     risk_enabled   = false;
    bool     do_ab          = false;
    const char* cfg_b_name  = "config_b";
    double   cancel_ratio_b = 0.40;
    uint32_t max_order_size = 10000;
    double   fat_finger_pct = 0.10;
    uint64_t max_notional = 500000000ULL;
    bool     stp_enabled = false;
    uint32_t collar_ticks = 100;
    uint32_t auction_window = 10;
    double   auction_lvl_thresh = 5.0;
    const char* inject_failure = "none";


    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) {
            print_usage(argv[0]);
            return 0;
        }
        else if (!strcmp(argv[i], "--seed")          && i+1 < argc) seed          = (uint64_t)atoll(argv[++i]);
        else if (!strcmp(argv[i], "--num-orders")    && i+1 < argc) num_orders    = (uint32_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--cancel-ratio")  && i+1 < argc) cancel_ratio  = atof(argv[++i]);
        else if (!strcmp(argv[i], "--price-stddev")  && i+1 < argc) price_stddev  = atof(argv[++i]);
        else if (!strcmp(argv[i], "--config-name")   && i+1 < argc) cfg_name      = argv[++i];
        else if (!strcmp(argv[i], "--core-id")       && i+1 < argc) core_id       = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--db-path")       && i+1 < argc) db_path       = argv[++i];
        else if (!strcmp(argv[i], "--runs")          && i+1 < argc) runs          = (uint32_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--warmups")       && i+1 < argc) warmups       = (uint32_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--sweep-policy")  && i+1 < argc) sweep_policy  = argv[++i];
        else if (!strcmp(argv[i], "--input-itch")     && i+1 < argc) input_itch    = argv[++i];
        else if (!strcmp(argv[i], "--itch-symbol")    && i+1 < argc) itch_symbol   = argv[++i];
        else if (!strcmp(argv[i], "--regime")         && i+1 < argc) regime        = argv[++i];
        else if (!strcmp(argv[i], "--mode")           && i+1 < argc) mode          = argv[++i];
        else if (!strcmp(argv[i], "--risk-enabled"))                 risk_enabled  = true;
        else if (!strcmp(argv[i], "--max-order-size")  && i+1 < argc) max_order_size = (uint32_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--fat-finger-pct")  && i+1 < argc) fat_finger_pct = atof(argv[++i]);
        else if (!strcmp(argv[i], "--max-notional")    && i+1 < argc) max_notional = (uint64_t)atoll(argv[++i]);
        else if (!strcmp(argv[i], "--stp-enabled"))                  stp_enabled = true;
        else if (!strcmp(argv[i], "--collar-ticks")    && i+1 < argc) collar_ticks = (uint32_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--auction-window")  && i+1 < argc) auction_window = (uint32_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--auction-lvl-thresh") && i+1 < argc) auction_lvl_thresh = atof(argv[++i]);
        else if (!strcmp(argv[i], "--ab"))                           do_ab         = true;
        else if (!strcmp(argv[i], "--config-b-name") && i+1 < argc) cfg_b_name    = argv[++i];
        else if (!strcmp(argv[i], "--cancel-ratio-b")&&i+1 < argc) cancel_ratio_b= atof(argv[++i]);
        else if (!strcmp(argv[i], "--inject-failure") && i+1 < argc) inject_failure = argv[++i];
        else {
            fprintf(stderr, "Unknown argument: %s\n", argv[i]);
            print_usage(argv[0]);
            return 1;
        }
    }









    EnvValidator env_val;
    EnvReport    env = env_val.validate(core_id);

    printf("=== Environment ===\n");
    printf("  invariant_tsc  : %s\n", env.invariant_tsc ? "YES" : "NO");
    printf("  freq_governor  : %s\n", env.freq_governor.empty() ? "unknown" : env.freq_governor.c_str());
    printf("  turbo_off      : %s\n", env.turbo_off ? "YES" : "NO");
    printf("  cpu_affinity   : REQUESTED (core %d)\n", core_id);
    printf("  core_isolated  : %s (core %d)\n", env.core_isolated ? "YES" : "NO", core_id);
    printf("  thp_disabled   : %s\n", env.thp_disabled ? "YES" : "NO");
    printf("  env_quality    : %s\n",
           env.quality == EnvQuality::CONTROLLED ? "CONTROLLED" : "DEGRADED");

    if (env.quality == EnvQuality::DEGRADED)
        printf("  WARNING: Environment is DEGRADED. Results may not be reproducible.\n");


    printf("\nCalibrating TSC...\n");
    double tsc_ghz = calibrate_tsc_ghz();
    printf("  TSC = %.3f GHz\n", tsc_ghz);

    if (tsc_ghz < 1.0 || tsc_ghz > 6.0) {
        fprintf(stderr, "ERROR: TSC calibration out of range (%.3f GHz). Aborting.\n", tsc_ghz);
        return 1;
    }


    Database db;
    if (!db.open(db_path)) {
        fprintf(stderr, "ERROR: Cannot open database '%s'\n", db_path);
        return 1;
    }
    db.init_schema();


    RunConfig cfg;
    cfg.seed         = seed;
    cfg.num_orders   = num_orders;
    cfg.cancel_ratio = cancel_ratio;
    cfg.price_stddev = price_stddev;
    cfg.config_name  = cfg_name;
    cfg.core_id      = core_id;
    cfg.runs         = runs;
    cfg.warmups      = warmups;
    cfg.sweep_policy = sweep_policy;
    cfg.regime       = regime;
    cfg.mode         = mode;
    cfg.env_quality  = env.quality == EnvQuality::CONTROLLED ? "CONTROLLED" : "DEGRADED";
    cfg.input_itch   = input_itch;
    cfg.itch_symbol  = itch_symbol;
    cfg.risk_enabled = risk_enabled;
    cfg.max_order_size = max_order_size;
    cfg.fat_finger_pct = fat_finger_pct;
    cfg.max_notional = max_notional;
    cfg.stp_enabled = stp_enabled;
    cfg.collar_ticks = collar_ticks;
    cfg.auction_window = auction_window;
    cfg.auction_lvl_thresh = auction_lvl_thresh;
    cfg.inject_failure = inject_failure;

    ExperimentRunner runner(db, tsc_ghz);

    if (do_ab) {
        RunConfig cfg_b    = cfg;
        cfg_b.config_name  = cfg_b_name;
        cfg_b.cancel_ratio = cancel_ratio_b;
        runner.run_ab(cfg, cfg_b);
    } else {
        runner.run_single(cfg);
    }

    db.close();
    return 0;
}
