from typing import Any, Dict, List, Optional

from pydantic import BaseModel


class RunOut(BaseModel):
    run_id: int
    created_at: int
    seed: int
    num_orders: int
    cancel_ratio: float
    price_stddev: float
    config_name: str
    tsc_ghz: float
    env_quality: str
    env_score: Optional[int] = None
    env_explanation: Optional[str] = None
    fill_sha256: Optional[str] = None
    stability: Optional[float] = None
    status: str
    regime: Optional[str] = None
    regime_transitions: Optional[int] = None
    risk_rejects: Optional[int] = None
    sweep_policy: Optional[str] = None
    mode: Optional[str] = None
    inject_failure: Optional[str] = None
    risk_orders_checked: Optional[int] = None
    risk_kill_rejects: Optional[int] = None
    risk_fat_finger_rejects: Optional[int] = None
    risk_notional_rejects: Optional[int] = None
    risk_stp_rejects: Optional[int] = None
    risk_collar_rejects: Optional[int] = None
    risk_auction_halts: Optional[int] = None


class MetricOut(BaseModel):
    metric_id: int
    run_id: int
    throughput: Optional[int] = None
    p50_ns: Optional[int] = None
    p90_ns: Optional[int] = None
    p99_ns: Optional[int] = None
    p999_ns: Optional[int] = None
    max_ns: Optional[int] = None
    baseline_avg: Optional[int] = None
    overhead_pct: Optional[float] = None
    q_p99_ns: Optional[int] = None
    m_p99_ns: Optional[int] = None
    pub_p99_ns: Optional[int] = None


class SpikeOut(BaseModel):
    spike_id: int
    run_id: int
    order_id: int
    total_ns: int
    queue_wait_ns: Optional[int] = None
    match_ns: Optional[int] = None
    spike_class: Optional[str] = None
    queue_depth: Optional[int] = None
    best_bid: Optional[int] = None
    best_ask: Optional[int] = None
    pool_remain: Optional[int] = None


class CompareOut(BaseModel):
    run_a: int
    run_b: int
    delta_p99_ns: Optional[int] = None
    snr: Optional[float] = None
    welch_p: Optional[float] = None
    conclusion: str
    verdict: Optional[str] = None
    confidence: Optional[str] = None
    likely_cause: Optional[str] = None
    p99_change_pct: Optional[float] = None
    median_regression: Optional[bool] = None
    delta_p99_ci_low_ns: Optional[int] = None
    delta_p99_ci_high_ns: Optional[int] = None
    stat_note: Optional[str] = None


class RunConfig(BaseModel):
    seed: int = 42
    num_orders: int = 2000000
    cancel_ratio: float = 0.20
    price_stddev: float = 50.0
    config_name: str = "baseline"
    core_id: int = 2
    regime: str = "normal"
    sweep_policy: str = "canonical"
    mode: str = "benchmark"
    risk_enabled: bool = False
    runs: int = 1
    warmups: int = 1
    inject_failure: str = "none"


class RiskConfig(BaseModel):
    enabled: bool = False
    max_order_size: int = 10000
    fat_finger_pct: float = 0.10
    max_notional: int = 500_000_000
    stp_enabled: bool = False
    collar_ticks: int = 100
    auction_window: int = 10
    auction_lvl_thresh: float = 5.0


class RiskTelemetry(BaseModel):
    orders_checked: int = 0
    kill_rejects: int = 0
    fat_finger_rejects: int = 0
    notional_rejects: int = 0
    stp_rejects: int = 0
    collar_rejects: int = 0
    auction_halts: int = 0
    total_rejects: int = 0
    kill_switch_armed: bool = False


REGIME_NAMES = [
    "normal",
    "flash_crash",
    "liquidity_drought",
    "quote_stuffing",
    "toxic_sweep",
    "cancel_storm",
    "opening_burst",
    "mixed",
    "adversarial",
]


class RegimeEvent(BaseModel):
    seq: int
    regime: str
    ts: int


class RegimeStatus(BaseModel):
    current_regime: str
    transition_count: int
    available_regimes: List[str] = REGIME_NAMES


class ReplayStatus(BaseModel):
    loaded_run_id: Optional[int] = None
    current_event: int = 0
    total_events: int = 0
    is_playing: bool = False
    speed: float = 1.0


class LiveMetrics(BaseModel):
    run_id: Optional[int] = None
    p50_ns: Optional[int] = None
    p99_ns: Optional[int] = None
    p999_ns: Optional[int] = None
    max_ns: Optional[int] = None
    throughput: Optional[int] = None
    regime: Optional[str] = None
    risk_rejects: Optional[int] = None
    env_quality: Optional[str] = None
    status: str = "idle"
    ts: float = 0.0


class ReplayRequest(BaseModel):
    run_id: int
    options: Optional[Dict[str, Any]] = None
