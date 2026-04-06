const BASE = 'http://localhost:8000/api/v1';

export interface RunConfig {
  seed: number;
  num_orders: number;
  cancel_ratio: number;
  price_stddev: number;
  config_name: string;
  core_id: number;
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
  fill_sha256?: string;
  stability?: number;
  status: string;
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
}

async function apiFetch<T>(url: string, init?: RequestInit): Promise<T> {
  const res = await fetch(url, init);
  if (!res.ok) {
    const text = await res.text();
    throw new Error(`API error ${res.status}: ${text}`);
  }
  return res.json() as Promise<T>;
}

export const startRun = (cfg: RunConfig) =>
  apiFetch<{ status: string; pid: number }>(`${BASE}/runs`, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(cfg),
  });

export const getRun = (id: number) =>
  apiFetch<RunOut>(`${BASE}/runs/${id}`);

export const listRuns = (limit = 50) =>
  apiFetch<RunOut[]>(`${BASE}/runs?limit=${limit}`);

export const getMetrics = (runId: number) =>
  apiFetch<MetricOut>(`${BASE}/runs/${runId}/metrics`);

export const getSpikes = (runId: number, limit = 500) =>
  apiFetch<SpikesResponse>(`${BASE}/runs/${runId}/spikes?limit=${limit}`);

export const compareRuns = (a: number, b: number) =>
  apiFetch<CompareOut>(`${BASE}/compare?runA=${a}&runB=${b}`);

export const replayRun = (runId: number) =>
  apiFetch<{ source_run_id: number; replay_run_id: number; fill_match: boolean }>(
    `${BASE}/runs/${runId}/replay`,
    { method: 'POST' }
  );
