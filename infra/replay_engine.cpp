#include "replay_engine.h"
#include "../storage/db.h"
#include <fstream>
#include <vector>
#include <cstdio>

bool ReplayEngine::replay(const std::string& order_log_path,
                          const std::string& expected_sha256,
                          double             tsc_ghz,
                          int64_t*           new_run_id,
                          Database&          db,
                          uint32_t           num_orders,
                          double             cancel_ratio,
                          uint32_t           min_price)
{
    // Load orders from binary file
    std::vector<Order> orders(num_orders);
    FILE* f = fopen(order_log_path.c_str(), "rb");
    if (!f) {
        fprintf(stderr, "[ReplayEngine] Cannot open order log: %s\n", order_log_path.c_str());
        if (new_run_id) *new_run_id = -1;
        return false;
    }
    size_t read_count = fread(orders.data(), sizeof(Order), num_orders, f);
    fclose(f);
    if (read_count != num_orders) {
        fprintf(stderr, "[ReplayEngine] Short read: got %zu, expected %u\n", read_count, num_orders);
        if (new_run_id) *new_run_id = -1;
        return false;
    }

    // Allocate output buffers
    auto* records = new PackedLatencyRecord[num_orders];
    auto* spikes  = new SpikeEvent[100000];

    // Run engine with RecordingProbe
    uint64_t thresh = (uint64_t)(500.0 * tsc_ghz);
    MatchingEngine<RecordingProbe> eng;
    eng.init(num_orders, cancel_ratio, tsc_ghz, thresh, records, spikes, min_price);

    RunStats rs = eng.run(orders.data());
    eng.destroy();

    // Drain fill ring to a temp binary log for SHA-256 comparison
    std::string replay_log = order_log_path + ".replay";
    BinaryLog blog;
    blog.open(replay_log, num_orders * sizeof(FillRecord) + 4096);

    FillRecord fr;
    while (eng.fill_ring_.pop(fr)) {
        blog.append(fr);
    }

    std::string actual_sha = blog.sha256();
    blog.close();
    remove(replay_log.c_str());

    bool fill_match = (actual_sha == expected_sha256);

    // Store replay run in DB
    RunRecord rr{};
    rr.config_name   = "replay";
    rr.env_quality   = "CONTROLLED";
    rr.status        = fill_match ? "complete" : "replay_hash_mismatch";
    rr.tsc_ghz       = tsc_ghz;
    rr.stability     = 0.0;
    rr.num_orders    = num_orders;
    rr.seed          = 0;
    rr.cancel_ratio  = cancel_ratio;
    rr.price_stddev  = 0.0;
    rr.fill_sha256   = actual_sha;
    rr.created_at    = 0;

    int64_t rid = db.insert_run(rr);
    if (new_run_id) *new_run_id = rid;

    delete[] records;
    delete[] spikes;
    return fill_match;
}
