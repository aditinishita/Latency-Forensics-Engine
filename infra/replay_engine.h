#pragma once
#include "../engine/matching_engine.h"
#include "binary_log.h"
#include <string>
#include <cstdint>


class Database;



class ReplayEngine {
public:



    bool replay(const std::string& order_log_path,
                const std::string& expected_sha256,
                double             tsc_ghz,
                int64_t*           new_run_id,
                Database&          db,
                uint32_t           num_orders,
                double             cancel_ratio = 0.20,
                uint32_t           min_price    = 8500);
};
