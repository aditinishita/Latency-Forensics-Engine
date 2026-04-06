import { useState, useEffect } from 'react';
import {
  BarChart, Bar, XAxis, YAxis, Tooltip, CartesianGrid,
  ResponsiveContainer, Cell, ReferenceLine, Legend,
} from 'recharts';
import { getMetrics, MetricOut } from '../api/client';

interface Props { runId: number }

const COLORS = {
  total:   '#89b4fa',
  queue:   '#a6e3a1',
  match:   '#fab387',
  publish: '#cba6f7',
};

export default function LatencyDistribution({ runId }: Props) {
  const [metrics, setMetrics] = useState<MetricOut | null>(null);
  const [error,   setError]   = useState('');

  useEffect(() => {
    if (!runId) return;
    getMetrics(runId)
      .then(setMetrics)
      .catch(e => setError(e.message));
  }, [runId]);

  if (error)   return <div style={{ padding: 24, color: '#f38ba8' }}>Error: {error}</div>;
  if (!metrics) return <div style={{ padding: 24, color: '#6c7086' }}>Select a run ID to view latency data.</div>;

  const pctData = [
    { name: 'p50',  ns: metrics.p50_ns  ?? 0 },
    { name: 'p90',  ns: metrics.p90_ns  ?? 0 },
    { name: 'p99',  ns: metrics.p99_ns  ?? 0 },
    { name: 'p999', ns: metrics.p999_ns ?? 0 },
    { name: 'max',  ns: metrics.max_ns  ?? 0 },
  ];

  const componentData = [
    { name: 'p99 Queue',   ns: metrics.q_p99_ns   ?? 0 },
    { name: 'p99 Match',   ns: metrics.m_p99_ns   ?? 0 },
    { name: 'p99 Publish', ns: metrics.pub_p99_ns ?? 0 },
  ];

  const fmt = (ns: number) =>
    ns >= 1000 ? `${(ns / 1000).toFixed(1)} µs` : `${ns} ns`;

  return (
    <div style={{ padding: 24 }}>
      <h2 style={{ color: '#89b4fa', marginBottom: 4 }}>📊 Latency Distribution</h2>
      <p style={{ color: '#6c7086', fontSize: 13, marginBottom: 20 }}>
        Run #{runId} · {(metrics.throughput ?? 0).toLocaleString()} ops/sec ·
        Overhead {((metrics.overhead_pct ?? 0) * 100).toFixed(1)}%
      </p>

      {/* Percentile bar chart */}
      <div style={{ background: '#181825', borderRadius: 10, padding: 20, marginBottom: 20 }}>
        <h3 style={{ color: '#cba6f7', fontSize: 15, marginBottom: 12 }}>Total Latency Percentiles</h3>
        <ResponsiveContainer width="100%" height={280}>
          <BarChart data={pctData} margin={{ top: 5, right: 30, left: 20, bottom: 5 }}>
            <CartesianGrid strokeDasharray="3 3" stroke="#313244" />
            <XAxis dataKey="name" tick={{ fill: '#6c7086', fontSize: 12 }} />
            <YAxis
              tick={{ fill: '#6c7086', fontSize: 11 }}
              tickFormatter={v => v >= 1000 ? `${(v/1000).toFixed(0)}µs` : `${v}ns`}
            />
            <Tooltip
              contentStyle={{ background: '#1e1e2e', border: '1px solid #45475a', borderRadius: 8 }}
              formatter={(v: number) => [fmt(v), 'Latency']}
              labelStyle={{ color: '#cdd6f4' }}
            />
            <Bar dataKey="ns" radius={[4, 4, 0, 0]}>
              {pctData.map((_, i) => (
                <Cell key={i} fill={COLORS.total} fillOpacity={0.6 + i * 0.08} />
              ))}
            </Bar>
          </BarChart>
        </ResponsiveContainer>
      </div>

      {/* Summary table */}
      <div style={{ display: 'flex', gap: 16, marginBottom: 20 }}>
        <div style={{ background: '#181825', borderRadius: 10, padding: 20, flex: 1 }}>
          <h3 style={{ color: '#cba6f7', fontSize: 15, marginBottom: 12 }}>Percentile Ladder</h3>
          <table style={{ width: '100%', fontSize: 14, borderCollapse: 'collapse' }}>
            <tbody>
              {pctData.map(d => (
                <tr key={d.name} style={{ borderBottom: '1px solid #313244' }}>
                  <td style={{ padding: '6px 8px', color: '#6c7086', fontWeight: 600 }}>{d.name}</td>
                  <td style={{ padding: '6px 8px', color: '#cdd6f4', textAlign: 'right' }}>{fmt(d.ns)}</td>
                </tr>
              ))}
              <tr>
                <td style={{ padding: '6px 8px', color: '#6c7086', fontWeight: 600 }}>baseline</td>
                <td style={{ padding: '6px 8px', color: '#a6e3a1', textAlign: 'right' }}>
                  {fmt(metrics.baseline_avg ?? 0)}
                </td>
              </tr>
            </tbody>
          </table>
        </div>

        {/* Component breakdown */}
        <div style={{ background: '#181825', borderRadius: 10, padding: 20, flex: 1 }}>
          <h3 style={{ color: '#cba6f7', fontSize: 15, marginBottom: 12 }}>p99 Component Breakdown</h3>
          <ResponsiveContainer width="100%" height={160}>
            <BarChart data={componentData} layout="vertical"
              margin={{ top: 5, right: 20, left: 20, bottom: 5 }}>
              <CartesianGrid strokeDasharray="3 3" stroke="#313244" horizontal={false} />
              <XAxis type="number" tick={{ fill: '#6c7086', fontSize: 11 }}
                tickFormatter={v => v >= 1000 ? `${(v/1000).toFixed(0)}µs` : `${v}ns`} />
              <YAxis type="category" dataKey="name" width={90}
                tick={{ fill: '#6c7086', fontSize: 11 }} />
              <Tooltip
                contentStyle={{ background: '#1e1e2e', border: '1px solid #45475a', borderRadius: 8 }}
                formatter={(v: number) => [fmt(v), 'p99']}
              />
              <Bar dataKey="ns" radius={[0, 4, 4, 0]}>
                <Cell fill={COLORS.queue} />
                <Cell fill={COLORS.match} />
                <Cell fill={COLORS.publish} />
              </Bar>
            </BarChart>
          </ResponsiveContainer>
        </div>
      </div>
    </div>
  );
}
