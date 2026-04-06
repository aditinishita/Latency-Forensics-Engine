from pydantic import BaseModel
from typing import Optional, List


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
    fill_sha256: Optional[str] = None
    stability: Optional[float] = None
    status: str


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


class RunConfig(BaseModel):
    seed: int = 42
    num_orders: int = 2000000
    cancel_ratio: float = 0.20
    price_stddev: float = 50.0
    config_name: str = "baseline"
    core_id: int = 2
