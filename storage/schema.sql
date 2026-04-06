CREATE TABLE IF NOT EXISTS runs (
    run_id    INTEGER PRIMARY KEY AUTOINCREMENT,
    created_at INTEGER NOT NULL,
    seed       INTEGER NOT NULL,
    num_orders INTEGER NOT NULL,
    cancel_ratio REAL NOT NULL,
    price_stddev REAL NOT NULL,
    config_name TEXT NOT NULL,
    tsc_ghz    REAL NOT NULL,
    env_quality TEXT NOT NULL,  -- 'CONTROLLED' | 'DEGRADED'
    fill_sha256 TEXT,
    stability  REAL,
    status     TEXT NOT NULL    -- 'running' | 'complete' | 'failed'
);

CREATE TABLE IF NOT EXISTS metrics (
    metric_id   INTEGER PRIMARY KEY AUTOINCREMENT,
    run_id      INTEGER NOT NULL REFERENCES runs(run_id),
    throughput  INTEGER,
    p50_ns      INTEGER,
    p90_ns      INTEGER,
    p99_ns      INTEGER,
    p999_ns     INTEGER,
    max_ns      INTEGER,
    baseline_avg INTEGER,
    overhead_pct REAL,
    q_p99_ns    INTEGER,
    m_p99_ns    INTEGER,
    pub_p99_ns  INTEGER
);

CREATE TABLE IF NOT EXISTS spikes (
    spike_id    INTEGER PRIMARY KEY AUTOINCREMENT,
    run_id      INTEGER NOT NULL REFERENCES runs(run_id),
    order_id    INTEGER NOT NULL,
    total_ns    INTEGER NOT NULL,
    queue_wait_ns INTEGER,
    match_ns    INTEGER,
    class       TEXT NOT NULL,
    queue_depth INTEGER,
    best_bid    INTEGER,
    best_ask    INTEGER,
    pool_remain INTEGER
);
