CREATE TABLE IF NOT EXISTS runs (
    run_id       INTEGER PRIMARY KEY AUTOINCREMENT,
    created_at   INTEGER NOT NULL,
    seed         INTEGER NOT NULL,
    num_orders   INTEGER NOT NULL,
    cancel_ratio REAL NOT NULL,
    price_stddev REAL NOT NULL,
    config_name  TEXT NOT NULL,
    tsc_ghz      REAL NOT NULL,
    env_quality  TEXT NOT NULL,  -- 'CONTROLLED' | 'DEGRADED'
    fill_sha256  TEXT,
    stability    REAL,
    status       TEXT NOT NULL,  -- 'running' | 'complete' | 'failed'
    regime       TEXT,           -- market regime used for this run
    sweep_policy TEXT,           -- 'canonical' | 'toxic_defense'
    mode         TEXT,           -- 'benchmark' | 'venue' | 'chaos'
    inject_failure TEXT DEFAULT 'none',
    regime_transitions INTEGER DEFAULT 0,
    risk_rejects INTEGER DEFAULT 0,
    risk_orders_checked INTEGER DEFAULT 0,
    risk_kill_rejects INTEGER DEFAULT 0,
    risk_fat_finger_rejects INTEGER DEFAULT 0,
    risk_notional_rejects INTEGER DEFAULT 0,
    risk_stp_rejects INTEGER DEFAULT 0,
    risk_collar_rejects INTEGER DEFAULT 0,
    risk_auction_halts INTEGER DEFAULT 0
);

CREATE TABLE IF NOT EXISTS metrics (
    metric_id    INTEGER PRIMARY KEY AUTOINCREMENT,
    run_id       INTEGER NOT NULL REFERENCES runs(run_id),
    throughput   INTEGER,
    p50_ns       INTEGER,
    p90_ns       INTEGER,
    p99_ns       INTEGER,
    p999_ns      INTEGER,
    max_ns       INTEGER,
    baseline_avg INTEGER,
    overhead_pct REAL,
    q_p99_ns     INTEGER,
    m_p99_ns     INTEGER,
    pub_p99_ns   INTEGER
);

CREATE TABLE IF NOT EXISTS spikes (
    spike_id      INTEGER PRIMARY KEY AUTOINCREMENT,
    run_id        INTEGER NOT NULL REFERENCES runs(run_id),
    order_id      INTEGER NOT NULL,
    total_ns      INTEGER NOT NULL,
    queue_wait_ns INTEGER,
    match_ns      INTEGER,
    class         TEXT NOT NULL,
    queue_depth   INTEGER,
    best_bid      INTEGER,
    best_ask      INTEGER,
    pool_remain   INTEGER
);

CREATE TABLE IF NOT EXISTS regime_events (
    event_id INTEGER PRIMARY KEY AUTOINCREMENT,
    run_id   INTEGER NOT NULL REFERENCES runs(run_id),
    seq      INTEGER NOT NULL,
    regime   TEXT NOT NULL,
    ts       INTEGER NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_metrics_run   ON metrics(run_id);
CREATE INDEX IF NOT EXISTS idx_spikes_run    ON spikes(run_id);
CREATE INDEX IF NOT EXISTS idx_regime_run    ON regime_events(run_id);

CREATE TABLE IF NOT EXISTS degradation_timeline (
    snapshot_id INTEGER PRIMARY KEY AUTOINCREMENT,
    run_id INTEGER NOT NULL REFERENCES runs(run_id),
    order_index INTEGER NOT NULL,
    mahalanobis_d2 REAL NOT NULL,
    health_score REAL NOT NULL,
    regime INTEGER NOT NULL,
    horizon_seconds REAL NOT NULL,
    f0 REAL,f1 REAL,f2 REAL,f3 REAL,f4 REAL,f5 REAL,f6 REAL,f7 REAL,
    a0 REAL,a1 REAL,a2 REAL,a3 REAL,a4 REAL,a5 REAL,a6 REAL,a7 REAL
);

CREATE TABLE IF NOT EXISTS degradation_events (
    event_id INTEGER PRIMARY KEY AUTOINCREMENT,
    run_id INTEGER NOT NULL REFERENCES runs(run_id),
    order_index INTEGER NOT NULL,
    timestamp_ns INTEGER NOT NULL,
    old_regime INTEGER NOT NULL,
    new_regime INTEGER NOT NULL,
    mahalanobis_d2 REAL NOT NULL,
    health_score REAL NOT NULL,
    description TEXT
);

CREATE INDEX IF NOT EXISTS idx_degradation_timeline_run ON degradation_timeline(run_id, order_index);
CREATE INDEX IF NOT EXISTS idx_degradation_events_run ON degradation_events(run_id, order_index);

CREATE TABLE IF NOT EXISTS incident_frames (
    frame_id INTEGER PRIMARY KEY AUTOINCREMENT,
    run_id INTEGER NOT NULL REFERENCES runs(run_id),
    incident_id INTEGER NOT NULL,
    order_index INTEGER NOT NULL,
    timestamp_ns INTEGER NOT NULL,
    best_bid INTEGER,
    best_ask INTEGER,
    spread_ticks INTEGER,
    bid_top_volume INTEGER,
    ask_top_volume INTEGER,
    bid_top_orders INTEGER,
    ask_top_orders INTEGER,
    node_pool_remaining INTEGER,
    risk_rejects INTEGER,
    risk_orders_checked INTEGER,
    risk_auction_halts INTEGER,
    queue_pressure REAL,
    queue_entropy REAL,
    heartbeat_wobble_ns REAL,
    system_lag REAL,
    mahalanobis_d2 REAL,
    health_score REAL,
    prediction_regime INTEGER,
    horizon_seconds REAL,
    f0 REAL,f1 REAL,f2 REAL,f3 REAL,f4 REAL,f5 REAL,f6 REAL,f7 REAL,
    a0 REAL,a1 REAL,a2 REAL,a3 REAL,a4 REAL,a5 REAL,a6 REAL,a7 REAL
);

CREATE INDEX IF NOT EXISTS idx_incident_frames_run ON incident_frames(run_id, incident_id, order_index);

CREATE TABLE IF NOT EXISTS kernel_snapshots (
    snapshot_id INTEGER PRIMARY KEY AUTOINCREMENT,
    run_id INTEGER REFERENCES runs(run_id),
    captured_at INTEGER NOT NULL,
    order_index INTEGER,
    cpu_some_avg10 REAL,
    cpu_some_avg60 REAL,
    cpu_some_total INTEGER,
    memory_some_avg10 REAL,
    memory_full_avg10 REAL,
    io_some_avg10 REAL,
    io_full_avg10 REAL,
    ctxt_delta INTEGER,
    interrupt_delta INTEGER,
    softirq_delta INTEGER,
    net_rx_softirq_delta INTEGER,
    sched_softirq_delta INTEGER,
    timer_softirq_delta INTEGER,
    page_fault_delta INTEGER,
    major_fault_delta INTEGER,
    numa_miss_delta INTEGER,
    procs_running INTEGER,
    procs_blocked INTEGER,
    cpu_freq_mhz REAL,
    cpu_governor TEXT,
    source_quality TEXT NOT NULL,
    classification TEXT NOT NULL,
    evidence_json TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS incident_kernel_correlation (
    correlation_id INTEGER PRIMARY KEY AUTOINCREMENT,
    run_id INTEGER NOT NULL REFERENCES runs(run_id),
    snapshot_id INTEGER REFERENCES kernel_snapshots(snapshot_id),
    created_at INTEGER NOT NULL,
    market_condition TEXT NOT NULL,
    kernel_condition TEXT NOT NULL,
    attribution TEXT NOT NULL,
    confidence_pct REAL NOT NULL,
    mitigation TEXT NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_kernel_snapshots_run ON kernel_snapshots(run_id, captured_at);
CREATE INDEX IF NOT EXISTS idx_kernel_correlation_run ON incident_kernel_correlation(run_id, created_at);
