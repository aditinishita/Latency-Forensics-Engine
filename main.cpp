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
    printf("  --ab               run A/B experiment with two configs\n");
    printf("  --config-b-name S  config B name (for --ab mode)\n");
    printf("  --cancel-ratio-b F cancel ratio for config B\n");
    printf("  --help             show this help\n");
}

int main(int argc, char** argv) {
    // ── Defaults ──
    uint64_t seed           = 42;
    uint32_t num_orders     = 2000000;
    double   cancel_ratio   = 0.20;
    double   price_stddev   = 50.0;
    const char* cfg_name    = "baseline";
    int      core_id        = 2;
    const char* db_path     = "latency.db";
    bool     do_ab          = false;
    const char* cfg_b_name  = "config_b";
    double   cancel_ratio_b = 0.40;

    // ── Parse args ──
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
        else if (!strcmp(argv[i], "--ab"))                           do_ab         = true;
        else if (!strcmp(argv[i], "--config-b-name") && i+1 < argc) cfg_b_name    = argv[++i];
        else if (!strcmp(argv[i], "--cancel-ratio-b")&& i+1 < argc) cancel_ratio_b= atof(argv[++i]);
        else {
            fprintf(stderr, "Unknown argument: %s\n", argv[i]);
            print_usage(argv[0]);
            return 1;
        }
    }

    // ── TSC invariance check ──
    // if (!check_invariant_tsc()) {
    //     fprintf(stderr, "ERROR: TSC not invariant — timing unreliable on this CPU.\n");
    //     fprintf(stderr, "       Disable power management and ensure invariant TSC support.\n");
    //     return 1;
    // }

    // ── Environment validation ──
    EnvValidator env_val;
    EnvReport    env = env_val.validate(core_id);

    printf("=== Environment ===\n");
    printf("  invariant_tsc  : %s\n", env.invariant_tsc ? "YES" : "NO");
    printf("  freq_governor  : %s\n", env.freq_governor.c_str());
    printf("  turbo_off      : %s\n", env.turbo_off ? "YES" : "NO");
    printf("  core_isolated  : %s (core %d)\n", env.core_isolated ? "YES" : "NO", core_id);
    printf("  thp_disabled   : %s\n", env.thp_disabled ? "YES" : "NO");
    printf("  env_quality    : %s\n",
           env.quality == EnvQuality::CONTROLLED ? "CONTROLLED" : "DEGRADED");

    if (env.quality == EnvQuality::DEGRADED)
        printf("  WARNING: Environment is DEGRADED. Results may not be reproducible.\n");

    // ── TSC calibration ──
    printf("\nCalibrating TSC...\n");
    double tsc_ghz = calibrate_tsc_ghz();
    printf("  TSC = %.3f GHz\n", tsc_ghz);

    if (tsc_ghz < 1.0 || tsc_ghz > 6.0) {
        fprintf(stderr, "ERROR: TSC calibration out of range (%.3f GHz). Aborting.\n", tsc_ghz);
        return 1;
    }

    // ── Open database ──
    Database db;
    if (!db.open(db_path)) {
        fprintf(stderr, "ERROR: Cannot open database '%s'\n", db_path);
        return 1;
    }
    db.init_schema();

    // ── Build config ──
    RunConfig cfg;
    cfg.seed         = seed;
    cfg.num_orders   = num_orders;
    cfg.cancel_ratio = cancel_ratio;
    cfg.price_stddev = price_stddev;
    cfg.config_name  = cfg_name;
    cfg.core_id      = core_id;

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
