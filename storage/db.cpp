#include "db.h"
#include <cstdio>
#include <stdexcept>

bool Database::open(const std::string& path) {
    int rc = sqlite3_open(path.c_str(), &db_);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "[DB] Cannot open database: %s\n", sqlite3_errmsg(db_));
        return false;
    }
    // Enable WAL for concurrent reads (API server) and writes (engine)
    sqlite3_exec(db_, "PRAGMA journal_mode=WAL;", nullptr, nullptr, nullptr);
    sqlite3_exec(db_, "PRAGMA synchronous=NORMAL;", nullptr, nullptr, nullptr);
    return true;
}

void Database::close() {
    if (db_) {
        sqlite3_close(db_);
        db_ = nullptr;
    }
}

void Database::init_schema() {
    const char* sql =
        "CREATE TABLE IF NOT EXISTS runs ("
        "run_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "created_at INTEGER NOT NULL,"
        "seed INTEGER NOT NULL,"
        "num_orders INTEGER NOT NULL,"
        "cancel_ratio REAL NOT NULL,"
        "price_stddev REAL NOT NULL,"
        "config_name TEXT NOT NULL,"
        "tsc_ghz REAL NOT NULL,"
        "env_quality TEXT NOT NULL,"
        "fill_sha256 TEXT,"
        "stability REAL,"
        "status TEXT NOT NULL);"

        "CREATE TABLE IF NOT EXISTS metrics ("
        "metric_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "run_id INTEGER NOT NULL,"
        "throughput INTEGER,"
        "p50_ns INTEGER,p90_ns INTEGER,p99_ns INTEGER,"
        "p999_ns INTEGER,max_ns INTEGER,"
        "baseline_avg INTEGER,overhead_pct REAL,"
        "q_p99_ns INTEGER,m_p99_ns INTEGER,pub_p99_ns INTEGER);"

        "CREATE TABLE IF NOT EXISTS spikes ("
        "spike_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "run_id INTEGER NOT NULL,"
        "order_id INTEGER NOT NULL,"
        "total_ns INTEGER NOT NULL,"
        "queue_wait_ns INTEGER,match_ns INTEGER,"
        "class TEXT NOT NULL,"
        "queue_depth INTEGER,best_bid INTEGER,"
        "best_ask INTEGER,pool_remain INTEGER);";

    char* err = nullptr;
    int rc = sqlite3_exec(db_, sql, nullptr, nullptr, &err);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "[DB] init_schema error: %s\n", err);
        sqlite3_free(err);
    }
}

int64_t Database::insert_run(const RunRecord& r) {
    const char* q =
        "INSERT INTO runs(created_at,seed,num_orders,cancel_ratio,price_stddev,"
        "config_name,tsc_ghz,env_quality,fill_sha256,stability,status)"
        " VALUES(?,?,?,?,?,?,?,?,?,?,?)";
    sqlite3_stmt* s;
    sqlite3_prepare_v2(db_, q, -1, &s, nullptr);
    sqlite3_bind_int64(s,  1, (int64_t)r.created_at);
    sqlite3_bind_int64(s,  2, (int64_t)r.seed);
    sqlite3_bind_int  (s,  3, (int)r.num_orders);
    sqlite3_bind_double(s, 4, r.cancel_ratio);
    sqlite3_bind_double(s, 5, r.price_stddev);
    sqlite3_bind_text  (s, 6, r.config_name.c_str(),  -1, SQLITE_TRANSIENT);
    sqlite3_bind_double(s, 7, r.tsc_ghz);
    sqlite3_bind_text  (s, 8, r.env_quality.c_str(),  -1, SQLITE_TRANSIENT);
    sqlite3_bind_text  (s, 9, r.fill_sha256.c_str(),  -1, SQLITE_TRANSIENT);
    sqlite3_bind_double(s, 10, r.stability);
    sqlite3_bind_text  (s, 11, r.status.c_str(),      -1, SQLITE_TRANSIENT);
    sqlite3_step(s);
    int64_t id = sqlite3_last_insert_rowid(db_);
    sqlite3_finalize(s);
    return id;
}

void Database::update_run_status(int64_t id, const std::string& status) {
    const char* q = "UPDATE runs SET status=? WHERE run_id=?";
    sqlite3_stmt* s;
    sqlite3_prepare_v2(db_, q, -1, &s, nullptr);
    sqlite3_bind_text (s, 1, status.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(s, 2, id);
    sqlite3_step(s);
    sqlite3_finalize(s);
}

void Database::insert_metrics(const MetricRecord& m) {
    const char* q =
        "INSERT INTO metrics(run_id,throughput,p50_ns,p90_ns,p99_ns,p999_ns,"
        "max_ns,baseline_avg,overhead_pct,q_p99_ns,m_p99_ns,pub_p99_ns)"
        " VALUES(?,?,?,?,?,?,?,?,?,?,?,?)";
    sqlite3_stmt* s;
    sqlite3_prepare_v2(db_, q, -1, &s, nullptr);
    sqlite3_bind_int64 (s,  1, m.run_id);
    sqlite3_bind_int64 (s,  2, (int64_t)m.throughput);
    sqlite3_bind_int64 (s,  3, (int64_t)m.p50_ns);
    sqlite3_bind_int64 (s,  4, (int64_t)m.p90_ns);
    sqlite3_bind_int64 (s,  5, (int64_t)m.p99_ns);
    sqlite3_bind_int64 (s,  6, (int64_t)m.p999_ns);
    sqlite3_bind_int64 (s,  7, (int64_t)m.max_ns);
    sqlite3_bind_int64 (s,  8, (int64_t)m.baseline_avg);
    sqlite3_bind_double(s,  9, m.overhead_pct);
    sqlite3_bind_int64 (s, 10, (int64_t)m.q_p99_ns);
    sqlite3_bind_int64 (s, 11, (int64_t)m.m_p99_ns);
    sqlite3_bind_int64 (s, 12, (int64_t)m.pub_p99_ns);
    sqlite3_step(s);
    sqlite3_finalize(s);
}

void Database::insert_spike(const SpikeRecord& sp) {
    const char* q =
        "INSERT INTO spikes(run_id,order_id,total_ns,queue_wait_ns,match_ns,"
        "class,queue_depth,best_bid,best_ask,pool_remain)"
        " VALUES(?,?,?,?,?,?,?,?,?,?)";
    sqlite3_stmt* s;
    sqlite3_prepare_v2(db_, q, -1, &s, nullptr);
    sqlite3_bind_int64(s,  1, sp.run_id);
    sqlite3_bind_int64(s,  2, (int64_t)sp.order_id);
    sqlite3_bind_int64(s,  3, (int64_t)sp.total_ns);
    sqlite3_bind_int64(s,  4, (int64_t)sp.queue_wait_ns);
    sqlite3_bind_int64(s,  5, (int64_t)sp.match_ns);
    sqlite3_bind_text (s,  6, sp.spike_class.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int  (s,  7, (int)sp.queue_depth);
    sqlite3_bind_int  (s,  8, (int)sp.best_bid);
    sqlite3_bind_int  (s,  9, (int)sp.best_ask);
    sqlite3_bind_int  (s, 10, (int)sp.pool_remain);
    sqlite3_step(s);
    sqlite3_finalize(s);
}

RunRecord Database::get_run(int64_t id) {
    const char* q = "SELECT * FROM runs WHERE run_id=?";
    sqlite3_stmt* s;
    sqlite3_prepare_v2(db_, q, -1, &s, nullptr);
    sqlite3_bind_int64(s, 1, id);

    RunRecord r{};
    if (sqlite3_step(s) == SQLITE_ROW) {
        r.run_id      = sqlite3_column_int64(s, 0);
        r.created_at  = (uint64_t)sqlite3_column_int64(s, 1);
        r.seed        = (uint64_t)sqlite3_column_int64(s, 2);
        r.num_orders  = (uint32_t)sqlite3_column_int  (s, 3);
        r.cancel_ratio = sqlite3_column_double(s, 4);
        r.price_stddev = sqlite3_column_double(s, 5);
        auto cfg = sqlite3_column_text(s, 6);
        r.config_name = cfg ? (const char*)cfg : "";
        r.tsc_ghz     = sqlite3_column_double(s, 7);
        auto eq = sqlite3_column_text(s, 8);
        r.env_quality = eq ? (const char*)eq : "";
        auto sha = sqlite3_column_text(s, 9);
        r.fill_sha256 = sha ? (const char*)sha : "";
        r.stability   = sqlite3_column_double(s, 10);
        auto st = sqlite3_column_text(s, 11);
        r.status      = st ? (const char*)st : "";
    }
    sqlite3_finalize(s);
    return r;
}

MetricRecord Database::get_metrics(int64_t run_id) {
    const char* q = "SELECT * FROM metrics WHERE run_id=?";
    sqlite3_stmt* s;
    sqlite3_prepare_v2(db_, q, -1, &s, nullptr);
    sqlite3_bind_int64(s, 1, run_id);

    MetricRecord m{};
    if (sqlite3_step(s) == SQLITE_ROW) {
        m.run_id      = run_id;
        m.throughput  = (uint64_t)sqlite3_column_int64(s, 2);
        m.p50_ns      = (uint64_t)sqlite3_column_int64(s, 3);
        m.p90_ns      = (uint64_t)sqlite3_column_int64(s, 4);
        m.p99_ns      = (uint64_t)sqlite3_column_int64(s, 5);
        m.p999_ns     = (uint64_t)sqlite3_column_int64(s, 6);
        m.max_ns      = (uint64_t)sqlite3_column_int64(s, 7);
        m.baseline_avg = (uint64_t)sqlite3_column_int64(s, 8);
        m.overhead_pct = sqlite3_column_double(s, 9);
        m.q_p99_ns    = (uint64_t)sqlite3_column_int64(s, 10);
        m.m_p99_ns    = (uint64_t)sqlite3_column_int64(s, 11);
        m.pub_p99_ns  = (uint64_t)sqlite3_column_int64(s, 12);
    }
    sqlite3_finalize(s);
    return m;
}
