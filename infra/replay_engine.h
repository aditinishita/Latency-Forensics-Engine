#pragma once
#include "../engine/matching_engine.h"
#include "binary_log.h"
#include <string>
#include <cstdint>

// Forward declaration
class Database;

// ReplayEngine: loads a binary order log and re-executes it through the engine.
// Fill SHA-256 must match original run to prove determinism.
class ReplayEngine {
public:
    // Replay a prior run's order sequence from binary log.
    // Returns true if fill hash matches expected_sha256.
    // new_run_id receives the run_id of the replay run stored in DB.
    bool replay(const std::string& order_log_path,
                const std::string& expected_sha256,
                double             tsc_ghz,
                int64_t*           new_run_id,
                Database&          db,
                uint32_t           num_orders,
                double             cancel_ratio = 0.20,
                uint32_t           min_price    = 8500);
};
