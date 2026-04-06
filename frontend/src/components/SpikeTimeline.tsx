import { useState, useEffect } from 'react';
import {
  ScatterChart, Scatter, XAxis, YAxis, Tooltip,
  CartesianGrid, ResponsiveContainer, Legend,
} from 'recharts';
import { getSpikes, SpikeOut, SpikesResponse } from '../api/client';

interface Props { runId: number }

const CLASS_COLORS: Record<string, string> = {
  OS_INTERFERENCE: '#f38ba8',
  QUEUE_BACKLOG:   '#fab387',
  MATCH_PATHOLOGY: '#f9e2af',
  ALLOCATOR_STALL: '#cba6f7',
  UNKNOWN:         '#6c7086',
};

const ALL_CLASSES = Object.keys(CLASS_COLORS);

export default function SpikeTimeline({ runId }: Props) {
  const [data,     setData]     = useState<SpikesResponse | null>(null);
  const [selected, setSelected] = useState<SpikeOut | null>(null);
  const [visible,  setVisible]  = useState<Record<string, boolean>>(
    Object.fromEntries(ALL_CLASSES.map(c => [c, true]))
  );
  const [error, setError] = useState('');

  useEffect(() => {
    if (!runId) return;
    getSpikes(runId, 2000)
      .then(setData)
      .catch(e => setError(e.message));
  }, [runId]);

  if (error)  return <div style={{ padding: 24, color: '#f38ba8' }}>Error: {error}</div>;
  if (!data)  return <div style={{ padding: 24, color: '#6c7086' }}>Select a run ID to view spikes.</div>;

  // Build per-class scatter data
  const byClass: Record<string, { x: number; y: number; spike: SpikeOut }[]> = {};
  for (const cls of ALL_CLASSES) byClass[cls] = [];
  for (const sp of data.spikes) {
    const cls = sp.spike_class ?? 'UNKNOWN';
    if (byClass[cls]) {
      byClass[cls].push({ x: sp.order_id, y: sp.total_ns / 1000, spike: sp });
    }
  }

  const fmt = (ns: number) => ns >= 1000 ? `${(ns/1000).toFixed(1)} µs` : `${ns} ns`;

  const CustomTooltip = ({ active, payload }: { active?: boolean; payload?: { payload: { spike: SpikeOut } }[] }) => {
    if (!active || !payload?.length) return null;
    const sp = payload[0].payload.spike;
    return (
      <div style={{
        background: '#1e1e2e', border: '1px solid #45475a', borderRadius: 8,
        padding: '10px 14px', fontSize: 12, color: '#cdd6f4',
      }}>
        <div style={{ color: CLASS_COLORS[sp.spike_class ?? 'UNKNOWN'], fontWeight: 700, marginBottom: 4 }}>
          {sp.spike_class}
        </div>
        <div>Order: {sp.order_id.toLocaleString()}</div>
        <div>Total: {fmt(sp.total_ns)}</div>
        <div>Queue: {fmt(sp.queue_wait_ns ?? 0)}</div>
        <div>Match: {fmt(sp.match_ns ?? 0)}</div>
      </div>
    );
  };

  return (
    <div style={{ padding: 24 }}>
      <h2 style={{ color: '#89b4fa', marginBottom: 4 }}>🔍 Spike Timeline</h2>
      <p style={{ color: '#6c7086', fontSize: 13, marginBottom: 16 }}>
        Run #{runId} · {data.total_spikes} total spikes
      </p>

      {/* Class filter toggles */}
      <div style={{ display: 'flex', gap: 10, marginBottom: 16, flexWrap: 'wrap' }}>
        {ALL_CLASSES.map(cls => (
          <button
            key={cls}
            onClick={() => setVisible(v => ({ ...v, [cls]: !v[cls] }))}
            style={{
              padding: '5px 12px', borderRadius: 6, border: `2px solid ${CLASS_COLORS[cls]}`,
              background: visible[cls] ? CLASS_COLORS[cls] + '33' : 'transparent',
              color: visible[cls] ? CLASS_COLORS[cls] : '#6c7086',
              fontSize: 12, cursor: 'pointer', fontWeight: 600,
            }}
          >
            {cls} ({data.by_class[cls] ?? 0})
          </button>
        ))}
      </div>

      {/* Scatter plot */}
      <div style={{ background: '#181825', borderRadius: 10, padding: 20, marginBottom: 20 }}>
        <ResponsiveContainer width="100%" height={340}>
          <ScatterChart margin={{ top: 10, right: 30, left: 20, bottom: 20 }}>
            <CartesianGrid strokeDasharray="3 3" stroke="#313244" />
            <XAxis
              dataKey="x" type="number" name="Order Index"
              tick={{ fill: '#6c7086', fontSize: 11 }}
              label={{ value: 'Order Index', position: 'insideBottomRight', fill: '#6c7086', fontSize: 12 }}
            />
            <YAxis
              dataKey="y" type="number" name="Latency (µs)"
              tick={{ fill: '#6c7086', fontSize: 11 }}
              label={{ value: 'Latency (µs)', angle: -90, position: 'insideLeft', fill: '#6c7086', fontSize: 12 }}
            />
            <Tooltip content={<CustomTooltip />} />
            {ALL_CLASSES.filter(cls => visible[cls]).map(cls => (
              <Scatter
                key={cls}
                name={cls}
                data={byClass[cls]}
                fill={CLASS_COLORS[cls]}
                opacity={0.8}
                onClick={(d: { spike: SpikeOut }) => setSelected(d.spike)}
              />
            ))}
          </ScatterChart>
        </ResponsiveContainer>
      </div>

      {/* Detail panel */}
      {selected && (
        <div style={{ background: '#181825', borderRadius: 10, padding: 20, maxWidth: 500 }}>
          <div style={{ display: 'flex', justifyContent: 'space-between', marginBottom: 12 }}>
            <h3 style={{ color: CLASS_COLORS[selected.spike_class ?? 'UNKNOWN'], fontSize: 15 }}>
              {selected.spike_class} — Detail
            </h3>
            <button
              onClick={() => setSelected(null)}
              style={{ background: 'none', border: 'none', color: '#6c7086', cursor: 'pointer', fontSize: 18 }}
            >✕</button>
          </div>
          <table style={{ width: '100%', fontSize: 13, borderCollapse: 'collapse' }}>
            <tbody>
              {[
                ['Order ID',    selected.order_id.toLocaleString()],
                ['Total',       fmt(selected.total_ns)],
                ['Queue Wait',  fmt(selected.queue_wait_ns ?? 0)],
                ['Match',       fmt(selected.match_ns ?? 0)],
                ['Queue Depth', selected.queue_depth ?? '-'],
                ['Best Bid',    selected.best_bid ?? '-'],
                ['Best Ask',    selected.best_ask ?? '-'],
                ['Pool Remain', selected.pool_remain ?? '-'],
              ].map(([k, v]) => (
                <tr key={k as string} style={{ borderBottom: '1px solid #313244' }}>
                  <td style={{ padding: '5px 8px', color: '#6c7086', fontWeight: 600 }}>{k}</td>
                  <td style={{ padding: '5px 8px', color: '#cdd6f4', textAlign: 'right' }}>{v as string}</td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      )}
    </div>
  );
}
