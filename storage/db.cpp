#include "db.h"
#include <cstdio>
#include <stdexcept>

bool Database::open(const std::string& path) {
    int rc = sqlite3_open(path.c_str(), &db_);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "[DB] Cannot open database: %s\n", sqlite3_errmsg(db_));
        return false;
    }

    sqlite3_exec(db_, "PRAGMA journal_mode=DELETE;", nullptr, nullptr, nullptr);
    sqlite3_exec(db_, "PRAGMA synchronous=NORMAL;", nullptr, nullptr, nullptr);
    sqlite3_busy_timeout(db_, 30000);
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
        "status TEXT NOT NULL,"
        "regime TEXT,"
        "sweep_policy TEXT,"
        "mode TEXT,"
        "inject_failure TEXT DEFAULT 'none',"
        "regime_transitions INTEGER DEFAULT 0,"
        "risk_rejects INTEGER DEFAULT 0,"
        "risk_orders_checked INTEGER DEFAULT 0,"
        "risk_kill_rejects INTEGER DEFAULT 0,"
        "risk_fat_finger_rejects INTEGER DEFAULT 0,"
        "risk_notional_rejects INTEGER DEFAULT 0,"
        "risk_stp_rejects INTEGER DEFAULT 0,"
        "risk_collar_rejects INTEGER DEFAULT 0,"
        "risk_auction_halts INTEGER DEFAULT 0);"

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
        "best_ask INTEGER,pool_remain INTEGER);"

        "CREATE TABLE IF NOT EXISTS degradation_timeline ("
        "snapshot_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "run_id INTEGER NOT NULL,"
        "order_index INTEGER NOT NULL,"
        "mahalanobis_d2 REAL NOT NULL,"
        "health_score REAL NOT NULL,"
        "regime INTEGER NOT NULL,"
        "horizon_seconds REAL NOT NULL,"
        "f0 REAL,f1 REAL,f2 REAL,f3 REAL,f4 REAL,f5 REAL,f6 REAL,f7 REAL,"
        "a0 REAL,a1 REAL,a2 REAL,a3 REAL,a4 REAL,a5 REAL,a6 REAL,a7 REAL);"

        "CREATE TABLE IF NOT EXISTS degradation_events ("
        "event_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "run_id INTEGER NOT NULL,"
        "order_index INTEGER NOT NULL,"
        "timestamp_ns INTEGER NOT NULL,"
        "old_regime INTEGER NOT NULL,"
        "new_regime INTEGER NOT NULL,"
        "mahalanobis_d2 REAL NOT NULL,"
        "health_score REAL NOT NULL,"
        "description TEXT);"

        "CREATE TABLE IF NOT EXISTS incident_frames ("
        "frame_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "run_id INTEGER NOT NULL,"
        "incident_id INTEGER NOT NULL,"
        "order_index INTEGER NOT NULL,"
        "timestamp_ns INTEGER NOT NULL,"
        "best_bid INTEGER,best_ask INTEGER,spread_ticks INTEGER,"
        "bid_top_volume INTEGER,ask_top_volume INTEGER,"
        "bid_top_orders INTEGER,ask_top_orders INTEGER,"
        "node_pool_remaining INTEGER,"
        "risk_rejects INTEGER,risk_orders_checked INTEGER,risk_auction_halts INTEGER,"
        "queue_pressure REAL,queue_entropy REAL,heartbeat_wobble_ns REAL,system_lag REAL,"
        "mahalanobis_d2 REAL,health_score REAL,prediction_regime INTEGER,horizon_seconds REAL,"
        "f0 REAL,f1 REAL,f2 REAL,f3 REAL,f4 REAL,f5 REAL,f6 REAL,f7 REAL,"
        "a0 REAL,a1 REAL,a2 REAL,a3 REAL,a4 REAL,a5 REAL,a6 REAL,a7 REAL);";

    char* err = nullptr;
    int rc = sqlite3_exec(db_, sql, nullptr, nullptr, &err);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "[DB] init_schema error: %s\n", err);
        sqlite3_free(err);
    }
    sqlite3_exec(db_, "ALTER TABLE runs ADD COLUMN risk_orders_checked INTEGER DEFAULT 0;", nullptr, nullptr, nullptr);
    sqlite3_exec(db_, "ALTER TABLE runs ADD COLUMN risk_kill_rejects INTEGER DEFAULT 0;", nullptr, nullptr, nullptr);
    sqlite3_exec(db_, "ALTER TABLE runs ADD COLUMN risk_fat_finger_rejects INTEGER DEFAULT 0;", nullptr, nullptr, nullptr);
    sqlite3_exec(db_, "ALTER TABLE runs ADD COLUMN risk_notional_rejects INTEGER DEFAULT 0;", nullptr, nullptr, nullptr);
    sqlite3_exec(db_, "ALTER TABLE runs ADD COLUMN risk_stp_rejects INTEGER DEFAULT 0;", nullptr, nullptr, nullptr);
    sqlite3_exec(db_, "ALTER TABLE runs ADD COLUMN risk_collar_rejects INTEGER DEFAULT 0;", nullptr, nullptr, nullptr);
    sqlite3_exec(db_, "ALTER TABLE runs ADD COLUMN risk_auction_halts INTEGER DEFAULT 0;", nullptr, nullptr, nullptr);
    sqlite3_exec(db_, "ALTER TABLE runs ADD COLUMN inject_failure TEXT DEFAULT 'none';", nullptr, nullptr, nullptr);
}

int64_t Database::insert_run(const RunRecord& r) {
    const char* q =
        "INSERT INTO runs(created_at,seed,num_orders,cancel_ratio,price_stddev,"
        "config_name,tsc_ghz,env_quality,fill_sha256,stability,status,regime,sweep_policy,mode,inject_failure,"
        "regime_transitions,risk_rejects,risk_orders_checked,risk_kill_rejects,"
        "risk_fat_finger_rejects,risk_notional_rejects,risk_stp_rejects,risk_collar_rejects,risk_auction_halts)"
        " VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)";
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
    sqlite3_bind_text  (s, 12, r.regime.c_str(),      -1, SQLITE_TRANSIENT);
    sqlite3_bind_text  (s, 13, r.sweep_policy.c_str(),-1, SQLITE_TRANSIENT);
    sqlite3_bind_text  (s, 14, r.mode.c_str(),        -1, SQLITE_TRANSIENT);
    sqlite3_bind_text  (s, 15, r.inject_failure.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int   (s, 16, r.regime_transitions);
    sqlite3_bind_int   (s, 17, r.risk_rejects);
    sqlite3_bind_int   (s, 18, r.risk_orders_checked);
    sqlite3_bind_int   (s, 19, r.risk_kill_rejects);
    sqlite3_bind_int   (s, 20, r.risk_fat_finger_rejects);
    sqlite3_bind_int   (s, 21, r.risk_notional_rejects);
    sqlite3_bind_int   (s, 22, r.risk_stp_rejects);
    sqlite3_bind_int   (s, 23, r.risk_collar_rejects);
    sqlite3_bind_int   (s, 24, r.risk_auction_halts);
    int step_rc = SQLITE_BUSY;
    for (int attempt = 0; attempt < 6; ++attempt) {
        step_rc = sqlite3_step(s);
        if (step_rc == SQLITE_DONE) break;
        if (step_rc != SQLITE_BUSY && step_rc != SQLITE_LOCKED) break;
        sqlite3_sleep(250 * (attempt + 1));
        sqlite3_reset(s);
    }
    if (step_rc != SQLITE_DONE) {
        fprintf(stderr, "[DB] insert_run error: %s\n", sqlite3_errmsg(db_));
        sqlite3_finalize(s);
        return 0;
    }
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

void Database::insert_incident_frame(const IncidentFrameRecord& frame) {
    const char* q =
        "INSERT INTO incident_frames(run_id,incident_id,order_index,timestamp_ns,"
        "best_bid,best_ask,spread_ticks,bid_top_volume,ask_top_volume,bid_top_orders,ask_top_orders,"
        "node_pool_remaining,risk_rejects,risk_orders_checked,risk_auction_halts,"
        "queue_pressure,queue_entropy,heartbeat_wobble_ns,system_lag,"
        "mahalanobis_d2,health_score,prediction_regime,horizon_seconds,"
        "f0,f1,f2,f3,f4,f5,f6,f7,a0,a1,a2,a3,a4,a5,a6,a7)"
        " VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)";
    sqlite3_stmt* s;
    sqlite3_prepare_v2(db_, q, -1, &s, nullptr);
    sqlite3_bind_int64(s, 1, frame.run_id);
    sqlite3_bind_int(s, 2, (int)frame.incident_id);
    sqlite3_bind_int(s, 3, (int)frame.order_index);
    sqlite3_bind_int64(s, 4, (int64_t)frame.timestamp_ns);
    sqlite3_bind_int(s, 5, (int)frame.best_bid);
    sqlite3_bind_int(s, 6, (int)frame.best_ask);
    sqlite3_bind_int(s, 7, (int)frame.spread_ticks);
    sqlite3_bind_int64(s, 8, (int64_t)frame.bid_top_volume);
    sqlite3_bind_int64(s, 9, (int64_t)frame.ask_top_volume);
    sqlite3_bind_int(s, 10, (int)frame.bid_top_orders);
    sqlite3_bind_int(s, 11, (int)frame.ask_top_orders);
    sqlite3_bind_int(s, 12, (int)frame.node_pool_remaining);
    sqlite3_bind_int(s, 13, (int)frame.risk_rejects);
    sqlite3_bind_int(s, 14, (int)frame.risk_orders_checked);
    sqlite3_bind_int(s, 15, (int)frame.risk_auction_halts);
    sqlite3_bind_double(s, 16, frame.queue_pressure);
    sqlite3_bind_double(s, 17, frame.queue_entropy);
    sqlite3_bind_double(s, 18, frame.heartbeat_wobble_ns);
    sqlite3_bind_double(s, 19, frame.system_lag);
    sqlite3_bind_double(s, 20, frame.mahalanobis_distance);
    sqlite3_bind_double(s, 21, frame.health_score);
    sqlite3_bind_int(s, 22, (int)frame.prediction_regime);
    sqlite3_bind_double(s, 23, frame.horizon_seconds);
    for (int i = 0; i < 8; i++) sqlite3_bind_double(s, 24 + i, frame.features[i]);
    for (int i = 0; i < 8; i++) sqlite3_bind_double(s, 32 + i, frame.attribution[i]);
    sqlite3_step(s);
    sqlite3_finalize(s);
}

RunRecord Database::get_run(int64_t id) {
    const char* q =
        "SELECT run_id,created_at,seed,num_orders,cancel_ratio,price_stddev,config_name,"
        "tsc_ghz,env_quality,fill_sha256,stability,status,regime,sweep_policy,mode,inject_failure,"
        "regime_transitions,risk_rejects,risk_orders_checked,risk_kill_rejects,"
        "risk_fat_finger_rejects,risk_notional_rejects,risk_stp_rejects,risk_collar_rejects,risk_auction_halts "
        "FROM runs WHERE run_id=?";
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
        auto rg = sqlite3_column_text(s, 12);
        r.regime      = rg ? (const char*)rg : "";
        auto sp = sqlite3_column_text(s, 13);
        r.sweep_policy = sp ? (const char*)sp : "";
        auto md = sqlite3_column_text(s, 14);
        r.mode        = md ? (const char*)md : "";
        auto inj = sqlite3_column_text(s, 15);
        r.inject_failure = inj ? (const char*)inj : "none";
        r.regime_transitions = (uint32_t)sqlite3_column_int(s, 16);
        r.risk_rejects       = (uint32_t)sqlite3_column_int(s, 17);
        r.risk_orders_checked = (uint32_t)sqlite3_column_int(s, 18);
        r.risk_kill_rejects = (uint32_t)sqlite3_column_int(s, 19);
        r.risk_fat_finger_rejects = (uint32_t)sqlite3_column_int(s, 20);
        r.risk_notional_rejects = (uint32_t)sqlite3_column_int(s, 21);
        r.risk_stp_rejects = (uint32_t)sqlite3_column_int(s, 22);
        r.risk_collar_rejects = (uint32_t)sqlite3_column_int(s, 23);
        r.risk_auction_halts = (uint32_t)sqlite3_column_int(s, 24);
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

void Database::insert_degradation_snapshot(int64_t run_id, uint32_t order_index,
                                           double mahalanobis_distance, double health_score,
                                           uint8_t regime, double horizon_seconds,
                                           const double* features, const double* attribution) {
    const char* q =
        "INSERT INTO degradation_timeline(run_id,order_index,mahalanobis_d2,health_score,"
        "regime,horizon_seconds,f0,f1,f2,f3,f4,f5,f6,f7,a0,a1,a2,a3,a4,a5,a6,a7)"
        " VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)";
    sqlite3_stmt* s;
    sqlite3_prepare_v2(db_, q, -1, &s, nullptr);
    sqlite3_bind_int64 (s,  1, run_id);
    sqlite3_bind_int   (s,  2, (int)order_index);
    sqlite3_bind_double(s,  3, mahalanobis_distance);
    sqlite3_bind_double(s,  4, health_score);
    sqlite3_bind_int   (s,  5, (int)regime);
    sqlite3_bind_double(s,  6, horizon_seconds);
    for (int i = 0; i < 8; i++) sqlite3_bind_double(s, 7  + i, features[i]);
    for (int i = 0; i < 8; i++) sqlite3_bind_double(s, 15 + i, attribution[i]);
    sqlite3_step(s);
    sqlite3_finalize(s);
}

void Database::insert_degradation_event(int64_t run_id, uint32_t order_index, uint64_t timestamp_ns,
                                        uint8_t old_regime, uint8_t new_regime,
                                        double mahalanobis_distance, double health_score,
                                        const char* description) {
    const char* q =
        "INSERT INTO degradation_events(run_id,order_index,timestamp_ns,old_regime,new_regime,"
        "mahalanobis_d2,health_score,description)"
        " VALUES(?,?,?,?,?,?,?,?)";
    sqlite3_stmt* s;
    sqlite3_prepare_v2(db_, q, -1, &s, nullptr);
    sqlite3_bind_int64 (s, 1, run_id);
    sqlite3_bind_int   (s, 2, (int)order_index);
    sqlite3_bind_int64 (s, 3, (int64_t)timestamp_ns);
    sqlite3_bind_int   (s, 4, (int)old_regime);
    sqlite3_bind_int   (s, 5, (int)new_regime);
    sqlite3_bind_double(s, 6, mahalanobis_distance);
    sqlite3_bind_double(s, 7, health_score);
    sqlite3_bind_text  (s, 8, description, -1, SQLITE_TRANSIENT);
    sqlite3_step(s);
    sqlite3_finalize(s);
}
