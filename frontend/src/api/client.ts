const BASE = (import.meta.env.VITE_API_BASE || '/api/v1').replace(/\/$/, '');



export interface RunConfig {
  seed: number;
  num_orders: number;
  cancel_ratio: number;
  price_stddev: number;
  config_name: string;
  core_id: number;
  regime?: string;
  sweep_policy?: string;
  mode?: string;
  risk_enabled?: boolean;
  runs?: number;
  warmups?: number;
  inject_failure?: string;
}

export interface RunOut {
  run_id: number;
  created_at: number;
  seed: number;
  num_orders: number;
  cancel_ratio: number;
  price_stddev: number;
  config_name: string;
  tsc_ghz: number;
  env_quality: string;
  env_score?: number;
  env_explanation?: string;
  fill_sha256?: string;
  stability?: number;
  status: string;
  regime?: string;
  sweep_policy?: string;
  mode?: string;
  regime_transitions?: number;
  risk_rejects?: number;
}

export interface MetricOut {
  metric_id: number;
  run_id: number;
  throughput?: number;
  p50_ns?: number;
  p90_ns?: number;
  p99_ns?: number;
  p999_ns?: number;
  max_ns?: number;
  baseline_avg?: number;
  overhead_pct?: number;
  q_p99_ns?: number;
  m_p99_ns?: number;
  pub_p99_ns?: number;
}

export interface SpikeOut {
  spike_id: number;
  run_id: number;
  order_id: number;
  total_ns: number;
  queue_wait_ns?: number;
  match_ns?: number;
  spike_class?: string;
  queue_depth?: number;
  best_bid?: number;
  best_ask?: number;
  pool_remain?: number;
}

export interface SpikesResponse {
  run_id: number;
  total_spikes: number;
  by_class: Record<string, number>;
  spikes: SpikeOut[];
}

export interface CompareOut {
  run_a: number;
  run_b: number;
  delta_p99_ns?: number;
  snr?: number;
  welch_p?: number;
  conclusion: string;
  verdict?: string;
  confidence?: string;
  likely_cause?: string;
  p99_change_pct?: number;
  median_regression?: boolean;
  delta_p99_ci_low_ns?: number;
  delta_p99_ci_high_ns?: number;
  stat_note?: string;
}



export interface LiveMetrics {
  run_id?: number;
  p50_ns?: number;
  p99_ns?: number;
  p999_ns?: number;
  max_ns?: number;
  throughput?: number;
  regime?: string;
  risk_rejects?: number;
  env_quality?: string;
  status: string;
  ts: number;
}



export interface RegimeStatus {
  current_regime: string;
  transition_count: number;
  available_regimes: string[];
}

export interface RegimeInfo {
  name: string;
  label: string;
  description: string;
  risk_level: string;
  cancel_ratio: number | null;
  aggressive_ratio: number | null;
  qty_scale: number | null;
  color: string;
}



export interface RiskConfig {
  enabled: boolean;
  max_order_size: number;
  fat_finger_pct: number;
  max_notional: number;
  stp_enabled: boolean;
  collar_ticks: number;
  auction_window: number;
  auction_lvl_thresh: number;
}

export interface RiskTelemetry {
  orders_checked: number;
  kill_rejects: number;
  fat_finger_rejects: number;
  notional_rejects: number;
  stp_rejects: number;
  collar_rejects: number;
  auction_halts: number;
  total_rejects: number;
  kill_switch_armed: boolean;
}



export interface ReplayStatus {
  loaded_run_id?: number;
  current_event: number;
  total_events: number;
  is_playing: boolean;
  speed: number;
}



async function apiFetch<T>(url: string, init?: RequestInit): Promise<T> {
  const res = await fetch(url, init);
  if (!res.ok) {
    const text = await res.text();
    throw new Error(`API ${res.status}: ${text}`);
  }
  return res.json() as Promise<T>;
}



export const startRun = (cfg: RunConfig) =>
  apiFetch<{ status: string; pid: number; cmd: string; run_id?: number }>(`${BASE}/runs`, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(cfg),
  });

export const getRun = (id: number) => apiFetch<RunOut>(`${BASE}/runs/${id}`);
export const listRuns = (limit = 50) => apiFetch<RunOut[]>(`${BASE}/runs?limit=${limit}`);
export const deleteRun = (id: number) =>
  apiFetch<{ deleted: number }>(`${BASE}/runs/${id}`, { method: 'DELETE' });



export const getMetrics = (runId: number) => apiFetch<MetricOut>(`${BASE}/runs/${runId}/metrics`);
export const metricsHistory = (limit = 30) => apiFetch<any[]>(`${BASE}/metrics/history?limit=${limit}`);

export function openMetricsStream(onMessage: (m: LiveMetrics) => void): EventSource {
  const es = new EventSource(`${BASE}/metrics/stream`);
  es.onmessage = (e) => {
    try {
      onMessage(JSON.parse(e.data) as LiveMetrics);
    } catch {

    }
  };
  return es;
}

export function openConsoleStream(onMessage: (line: string) => void): EventSource {
  const es = new EventSource(`${BASE.replace(/\/api\/v1$/, '')}/api/v1/console/stream`);
  es.onmessage = (e) => onMessage(e.data);
  return es;
}



export const getSpikes = (runId: number, limit = 500) =>
  apiFetch<SpikesResponse>(`${BASE}/runs/${runId}/spikes?limit=${limit}`);



export const compareRuns = (a: number, b: number) =>
  apiFetch<CompareOut>(`${BASE}/compare?runA=${a}&runB=${b}`);



export const replayRun = (runId: number) => apiFetch<any>(`${BASE}/runs/${runId}/replay`, { method: 'POST' });
export const getReplayStatus = () => apiFetch<ReplayStatus>(`${BASE}/replay/status`);
export const loadReplay = (runId: number) =>
  apiFetch<ReplayStatus>(`${BASE}/replay/load/${runId}`, { method: 'POST' });
export const seekReplay = (n: number) => apiFetch<ReplayStatus>(`${BASE}/replay/seek/${n}`, { method: 'POST' });
export const stepReplay = () => apiFetch<ReplayStatus>(`${BASE}/replay/step`, { method: 'POST' });
export const playReplay = (speed = 1.0) =>
  apiFetch<ReplayStatus>(`${BASE}/replay/play?speed=${speed}`, { method: 'POST' });
export const pauseReplay = () => apiFetch<ReplayStatus>(`${BASE}/replay/pause`, { method: 'POST' });



export const getRegime = () => apiFetch<RegimeStatus>(`${BASE}/regime/current`);
export const setRegime = (r: string) =>
  apiFetch<RegimeStatus>(`${BASE}/regime/set?regime=${r}`, { method: 'POST' });
export const getRegimeInfo = () => apiFetch<{ regimes: RegimeInfo[] }>(`${BASE}/regime/info`);
export const getRegimeTimeline = (runId: number) => apiFetch<any>(`${BASE}/regime/timeline/${runId}`);



export const getRiskConfig = () => apiFetch<RiskConfig>(`${BASE}/risk/config`);
export const setRiskConfig = (cfg: RiskConfig) =>
  apiFetch<RiskConfig>(`${BASE}/risk/config`, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(cfg),
  });
export const getRiskTelemetry = () => apiFetch<RiskTelemetry>(`${BASE}/risk/telemetry`);
export const armKillSwitch = () => apiFetch<any>(`${BASE}/risk/kill`, { method: 'POST' });
export const resetKillSwitch = () => apiFetch<any>(`${BASE}/risk/reset`, { method: 'POST' });
export const getRiskHistory = (limit = 30) => apiFetch<any[]>(`${BASE}/risk/history?limit=${limit}`);



export interface DegradationSnapshot {
  snapshot_id: number;
  run_id: number;
  order_index: number;
  mahalanobis_d2: number;
  health_score: number;
  regime: number;
  regime_label: string;
  horizon_seconds: number;
  features: number[];
  attribution: number[];
}

export interface DegradationEvent {
  event_id: number;
  run_id: number;
  order_index: number;
  timestamp_ns: number;
  old_regime: number;
  old_regime_label: string;
  new_regime: number;
  new_regime_label: string;
  mahalanobis_d2: number;
  health_score: number;
  description?: string;
}

export interface LatestDegradationScore {
  run_id: number;
  health_score: number;
  mahalanobis_d2: number;
  regime: number;
  regime_label: string;
  horizon_seconds: number;
  severity: string;
}

export interface DegradationHeatmap {
  run_id: number;
  features: string[];
  matrix: number[][];
}

export interface DegradationPostmortem {
  run_id: number;
  regime: string;
  inject_failure: string;
  final_health_score: number;
  final_regime: string;
  severity: string;
  regime_transitions: Array<{
    order_index: number;
    old_regime: string;
    new_regime: string;
    mahalanobis_d2: number;
    health_score: number;
    description: string;
  }>;
  causal_attribution_pct: Record<string, number>;
  feature_names: string[];
}

export interface DegradationEvaluation {
  run_id: number;
  prediction_state: string;
  degradation_class: string;
  warning_order_index?: number | null;
  breach_order_index?: number | null;
  lead_orders: number;
  lead_time_seconds: number;
  false_alarm: boolean;
  detected_before_breach: boolean;
  confidence_pct: number;
  precision_proxy: number;
  recall_proxy: number;
  top_root_causes: Array<{
    feature: string;
    attribution_pct: number;
    current_value: number;
  }>;
  causal_timeline: Array<{
    offset_seconds: number;
    order_index: number;
    event: string;
    detail: string;
  }>;
  survival: {
    breach_probability_5s: number;
    breach_probability_10s: number;
    expected_breach_seconds: number;
  };
  risk_curve: Array<{
    horizon_seconds: number;
    estimated_risk_usd: number;
  }>;
  recommended_interventions: Array<{
    action: string;
    expected_p99_reduction_pct: number;
    expected_throughput_gain_pct: number;
    rationale: string;
  }>;
  economic_impact: {
    estimated_missed_fills: number;
    estimated_spread_loss_usd: number;
    estimated_opportunity_cost_usd: number;
  };
  queue_position_impact: {
    expected_queue_position_loss: number;
    expected_fill_probability_loss_pct: number;
    expected_adverse_selection_cost_usd: number;
    expected_spread_capture_loss_usd: number;
  };
}



export const getDegradationTimeline = (runId: number, limit = 500) =>
  apiFetch<DegradationSnapshot[]>(`${BASE}/degradation/timeline/${runId}?limit=${limit}`);

export const getDegradationEvents = (runId: number) =>
  apiFetch<DegradationEvent[]>(`${BASE}/degradation/events/${runId}`);

export const getDegradationScore = (runId: number) =>
  apiFetch<LatestDegradationScore>(`${BASE}/degradation/score/${runId}`);

export const getDegradationHeatmap = (runId: number) =>
  apiFetch<DegradationHeatmap>(`${BASE}/degradation/heatmap/${runId}`);

export const getDegradationPostmortem = (runId: number) =>
  apiFetch<DegradationPostmortem>(`${BASE}/degradation/postmortem/${runId}`);

export const getDegradationEvaluation = (runId: number) =>
  apiFetch<DegradationEvaluation>(`${BASE}/degradation/evaluation/${runId}`);



export interface KernelSnapshot {
  snapshot_id?: number;
  run_id?: number | null;
  captured_at: number;
  order_index?: number | null;
  cpu_some_avg10?: number | null;
  cpu_some_avg60?: number | null;
  memory_some_avg10?: number | null;
  memory_full_avg10?: number | null;
  io_some_avg10?: number | null;
  io_full_avg10?: number | null;
  ctxt_delta?: number | null;
  interrupt_delta?: number | null;
  softirq_delta?: number | null;
  net_rx_softirq_delta?: number | null;
  sched_softirq_delta?: number | null;
  timer_softirq_delta?: number | null;
  page_fault_delta?: number | null;
  major_fault_delta?: number | null;
  numa_miss_delta?: number | null;
  procs_running?: number | null;
  procs_blocked?: number | null;
  cpu_freq_mhz?: number | null;
  cpu_governor?: string | null;
  source_quality: string;
  classification: string;
  evidence?: any;
  raw_totals?: Record<string, number | null>;
}

export interface KernelCorrelation {
  run_id: number;
  snapshot_id?: number | null;
  market_condition: string;
  kernel_condition: string;
  attribution: string;
  confidence_pct: number;
  mitigation: string;
  metric?: MetricOut | null;
  run?: RunOut;
  snapshot: KernelSnapshot;
}

export const getKernelSnapshot = () => apiFetch<KernelSnapshot>(`${BASE}/kernel/snapshot`);

export const captureKernelSnapshot = (runId?: number, orderIndex?: number) =>
  apiFetch<KernelSnapshot>(`${BASE}/kernel/snapshot`, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ run_id: runId, order_index: orderIndex }),
  });

export const getKernelTimeline = (runId: number, limit = 200) =>
  apiFetch<KernelSnapshot[]>(`${BASE}/kernel/timeline/${runId}?limit=${limit}`);

export const getKernelCorrelation = (runId: number) =>
  apiFetch<KernelCorrelation>(`${BASE}/kernel/correlation/${runId}`);
