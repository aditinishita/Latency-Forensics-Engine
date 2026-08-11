import { useState, useEffect } from 'react';
import {
  BarChart, Bar, XAxis, YAxis, Tooltip, CartesianGrid,
  ResponsiveContainer, Cell,
} from 'recharts';
import { getMetrics, MetricOut } from '../api/client';

interface Props { runId: number }

const COLORS = {
  total: '#89b4fa',
  queue: '#a6e3a1',
  match: '#fab387',
  publish: '#cba6f7',
};

function fmt(ns: number) {
  if (ns >= 1_000_000) return `${(ns / 1_000_000).toFixed(2)} ms`;
  if (ns >= 1000) return `${(ns / 1000).toFixed(1)} us`;
  return `${ns} ns`;
}

function axisFmt(ns: number) {
  if (ns >= 1_000_000) return `${(ns / 1_000_000).toFixed(1)}ms`;
  if (ns >= 1000) return `${(ns / 1000).toFixed(0)}us`;
  return `${ns}ns`;
}

function logAxisFmt(value: number) {
  return axisFmt(Math.pow(10, value));
}

export default function LatencyDistribution({ runId }: Props) {
  const [metrics, setMetrics] = useState<MetricOut | null>(null);
  const [error, setError] = useState('');

  useEffect(() => {
    if (!runId) return;
    setError('');
    setMetrics(null);
    getMetrics(runId)
      .then(setMetrics)
      .catch(e => setError(e.message));
  }, [runId]);

  if (error) return <div style={{ padding: 24, color: '#f38ba8' }}>Error: {error}</div>;
  if (!metrics) return <div style={{ padding: 24, color: '#6c7086' }}>Select a run ID to view latency data.</div>;

  const pctData = [
    { name: 'p50', ns: metrics.p50_ns ?? 0 },
    { name: 'p90', ns: metrics.p90_ns ?? 0 },
    { name: 'p99', ns: metrics.p99_ns ?? 0 },
    { name: 'p999', ns: metrics.p999_ns ?? 0 },
    { name: 'max', ns: metrics.max_ns ?? 0 },
  ];
  const pctChartData = pctData
    .filter(d => d.name !== 'max')
    .map(d => ({ ...d, logNs: Math.log10(Math.max(1, d.ns)) }));

  const componentData = [
    { name: 'Decode', ns: 0, note: 'not instrumented', color: '#45475a' },
    { name: 'Queue', ns: metrics.q_p99_ns ?? 0, note: 'p99 queue wait', color: COLORS.queue },
    { name: 'Book/Match', ns: metrics.m_p99_ns ?? 0, note: 'p99 matching path', color: COLORS.match },
    { name: 'Risk', ns: 0, note: 'not isolated in this metric row', color: '#45475a' },
    { name: 'Publish', ns: metrics.pub_p99_ns ?? 0, note: 'p99 publish path', color: COLORS.publish },
    {
      name: 'System',
      ns: Math.max(0, (metrics.p99_ns ?? 0) - (metrics.q_p99_ns ?? 0) - (metrics.m_p99_ns ?? 0) - (metrics.pub_p99_ns ?? 0)),
      note: 'p99 residual: host/runtime/publish remainder',
      color: '#f38ba8',
    },
  ];
  const totalComponentNs = Math.max(1, componentData.reduce((sum, row) => sum + row.ns, 0));
  const overheadPct = (metrics.overhead_pct ?? 0) * 100;
  const overheadLabel = overheadPct < 0
    ? `Speedup ${Math.abs(overheadPct).toFixed(1)}% vs baseline loop`
    : `Measured pipeline overhead vs baseline loop ${overheadPct.toFixed(1)}%`;

  const isNoisyTail = (metrics.p99_ns ?? 0) >= 50_000 || (metrics.p999_ns ?? 0) >= 100_000;

  return (
    <div style={{ padding: 24 }}>
      <h2 style={{ color: '#89b4fa', marginBottom: 4 }}>Latency Distribution</h2>
      <p style={{ color: '#6c7086', fontSize: 13, marginBottom: 20 }}>
        Run #{runId} / {(metrics.throughput ?? 0).toLocaleString()} ops/sec /
        {overheadLabel}
      </p>

      {isNoisyTail && (
        <div style={{ background: '#fab38722', border: '1px solid #fab387', color: '#f9e2af', borderRadius: 8, padding: 12, marginBottom: 16, fontSize: 13, lineHeight: 1.5 }}>
          Tail latency is dominated by host noise for this run. Treat p99/p999 as forensic evidence of interference, not as an optimized matching-engine claim.
        </div>
      )}

      <div style={{ background: '#181825', borderRadius: 8, padding: 20, marginBottom: 20 }}>
        <h3 style={{ color: '#cba6f7', fontSize: 15, marginBottom: 8 }}>Total Latency Percentiles (log scale)</h3>
        <div style={{ color: '#6c7086', fontSize: 12, marginBottom: 12 }}>
          Log scaling keeps p50/p90 visible when p99/p999 are inflated by tail outliers. Tooltip values remain measured latency.
        </div>
        <ResponsiveContainer width="100%" height={280}>
          <BarChart data={pctChartData} margin={{ top: 5, right: 30, left: 20, bottom: 5 }}>
            <CartesianGrid strokeDasharray="3 3" stroke="#313244" />
            <XAxis dataKey="name" tick={{ fill: '#6c7086', fontSize: 12 }} />
            <YAxis tick={{ fill: '#6c7086', fontSize: 11 }} tickFormatter={logAxisFmt} />
            <Tooltip
              contentStyle={{ background: '#1e1e2e', border: '1px solid #45475a', borderRadius: 8 }}
              formatter={(_v: number, _name, item: any) => [fmt(item.payload.ns), 'Latency']}
              labelStyle={{ color: '#cdd6f4' }}
            />
            <Bar dataKey="logNs" radius={[4, 4, 0, 0]}>
              {pctChartData.map((_, i) => (
                <Cell key={i} fill={COLORS.total} fillOpacity={0.6 + i * 0.08} />
              ))}
            </Bar>
          </BarChart>
        </ResponsiveContainer>
      </div>

      <div style={{ display: 'flex', gap: 16, marginBottom: 20, flexWrap: 'wrap' }}>
        <div style={{ background: '#181825', borderRadius: 8, padding: 20, flex: '1 1 320px' }}>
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
                <td style={{ padding: '6px 8px', color: '#6c7086', fontWeight: 600 }}>baseline loop avg</td>
                <td style={{ padding: '6px 8px', color: '#a6e3a1', textAlign: 'right' }}>
                  {fmt(metrics.baseline_avg ?? 0)}
                </td>
              </tr>
            </tbody>
          </table>
        </div>

        <div style={{ background: '#181825', borderRadius: 8, padding: 20, flex: '1 1 320px' }}>
          <h3 style={{ color: '#cba6f7', fontSize: 15, marginBottom: 8 }}>p99 Component Breakdown</h3>
          <div style={{ color: '#6c7086', fontSize: 12, marginBottom: 10 }}>
            Zero-width components are explicitly listed below the chart; they are not hidden as missing evidence.
          </div>
          <ResponsiveContainer width="100%" height={220}>
            <BarChart data={componentData} layout="vertical" margin={{ top: 5, right: 20, left: 78, bottom: 5 }}>
              <CartesianGrid strokeDasharray="3 3" stroke="#313244" horizontal={false} />
              <XAxis type="number" tick={{ fill: '#6c7086', fontSize: 11 }} tickFormatter={axisFmt} />
              <YAxis type="category" dataKey="name" width={96} tick={{ fill: '#6c7086', fontSize: 11 }} />
              <Tooltip
                contentStyle={{ background: '#1e1e2e', border: '1px solid #45475a', borderRadius: 8 }}
                formatter={(v: number, _name, item: any) => [v === 0 ? item.payload.note : `${fmt(v)} (${((v / totalComponentNs) * 100).toFixed(1)}%)`, 'p99']}
              />
              <Bar dataKey="ns" minPointSize={3} radius={[0, 4, 4, 0]}>
                {componentData.map((d) => (
                  <Cell key={d.name} fill={d.color} fillOpacity={d.ns === 0 ? 0.45 : 0.9} />
                ))}
              </Bar>
            </BarChart>
          </ResponsiveContainer>
          <div style={{ display: 'grid', gap: 6, marginTop: 10 }}>
            {componentData.map(row => (
              <div key={row.name} style={{ display: 'grid', gridTemplateColumns: '14px minmax(80px, 1fr) auto auto', gap: 8, alignItems: 'center', fontSize: 12 }}>
                <span style={{ width: 10, height: 10, borderRadius: 2, background: row.color, opacity: row.ns === 0 ? 0.45 : 1 }} />
                <span style={{ color: '#cdd6f4' }}>{row.name}</span>
                <span style={{ color: row.ns === 0 ? '#6c7086' : '#f9e2af' }}>{row.ns === 0 ? 'not instrumented' : fmt(row.ns)}</span>
                <span style={{ color: '#6c7086' }}>{row.ns === 0 ? '-' : `${((row.ns / totalComponentNs) * 100).toFixed(1)}%`}</span>
              </div>
            ))}
          </div>
        </div>
      </div>
    </div>
  );
}
