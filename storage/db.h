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
};

struct MetricRecord {
    int64_t  run_id;
    uint64_t throughput;
    uint64_t p50_ns, p90_ns, p99_ns, p999_ns, max_ns;
    uint64_t baseline_avg;
    double   overhead_pct;
    uint64_t q_p99_ns, m_p99_ns, pub_p99_ns;
};

// Spike record for DB storage (uses ns values, not TSC ticks)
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

// Database: thin C++ wrapper around SQLite3.
// No ORM. Prepared statements only. WAL mode enabled on open.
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

    RunRecord    get_run(int64_t id);
    MetricRecord get_metrics(int64_t run_id);
};
