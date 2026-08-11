import { useEffect, useMemo, useState } from 'react';
import { CartesianGrid, ResponsiveContainer, Scatter, ScatterChart, Tooltip, XAxis, YAxis } from 'recharts';
import { getSpikes, SpikeOut, SpikesResponse } from '../api/client';

interface Props {
  runId: number;
}

const CLASS_COLORS: Record<string, string> = {
  QUEUE_DELAY_SPIKE: '#fab387',
  MATCH_DELAY_SPIKE: '#f9e2af',
  MARKET_SWEEP_10_PLUS: '#cba6f7',
  ADVANCED_PATH: '#f38ba8',
  OS_INTERFERENCE: '#fab387',
  QUEUE_BACKLOG: '#89b4fa',
  MATCH_PATHOLOGY: '#cba6f7',
  ALLOCATOR_STALL: '#f38ba8',
  UNKNOWN: '#6c7086',
};

const colorFor = (cls: string) => CLASS_COLORS[cls] ?? '#94e2d5';
const labelFor = (cls: string) => cls.replace(/_/g, ' ');
const fmt = (ns: number) => (ns >= 1000 ? `${(ns / 1000).toFixed(1)} us` : `${ns} ns`);
type SortKey = 'latency' | 'order' | 'classification';

export default function SpikeTimeline({ runId }: Props) {
  const [data, setData] = useState<SpikesResponse | null>(null);
  const [selected, setSelected] = useState<SpikeOut | null>(null);
  const [visible, setVisible] = useState<Record<string, boolean>>({});
  const [sortKey, setSortKey] = useState<SortKey>('latency');
  const [error, setError] = useState('');

  useEffect(() => {
    if (!runId) return;
    setData(null);
    setSelected(null);
    setError('');
    getSpikes(runId, 5000)
      .then((res) => {
        setData(res);
        const classes = Object.keys(res.by_class);
        setVisible(Object.fromEntries(classes.map((cls) => [cls, true])));
      })
      .catch((e) => setError(e instanceof Error ? e.message : String(e)));
  }, [runId]);

  const classes = useMemo(() => Object.keys(data?.by_class ?? {}), [data]);
  const sortedSpikes = useMemo(() => {
    const rows = [...(data?.spikes ?? [])];
    rows.sort((a, b) => {
      if (sortKey === 'order') return a.order_id - b.order_id;
      if (sortKey === 'classification') return labelFor(a.spike_class ?? 'UNKNOWN').localeCompare(labelFor(b.spike_class ?? 'UNKNOWN')) || b.total_ns - a.total_ns;
      return b.total_ns - a.total_ns;
    });
    return rows;
  }, [data, sortKey]);
  const byClass = useMemo(() => {
    const grouped: Record<string, { x: number; y: number; spike: SpikeOut }[]> = {};
    for (const cls of classes) grouped[cls] = [];
    for (const sp of data?.spikes ?? []) {
      const cls = sp.spike_class ?? 'UNKNOWN';
      if (!grouped[cls]) grouped[cls] = [];
      grouped[cls].push({ x: sp.order_id, y: sp.total_ns / 1000, spike: sp });
    }
    return grouped;
  }, [classes, data]);

  if (error) return <div style={{ padding: 24, color: '#f38ba8' }}>Error: {error}</div>;
  if (!data) return <div style={{ padding: 24, color: '#6c7086' }}>Loading spikes for run #{runId}...</div>;

  return (
    <div style={{ padding: 24 }}>
      <h2 style={{ color: '#89b4fa', marginBottom: 4 }}>Spike Timeline</h2>
      <p style={{ color: '#6c7086', fontSize: 13, marginBottom: 16 }}>
        Run #{runId} - {data.total_spikes.toLocaleString()} total spikes
      </p>

      {data.total_spikes === 0 ? (
        <div style={{ background: '#181825', borderRadius: 10, padding: 20, color: '#6c7086' }}>
          No spikes were recorded for run #{runId}. Select a run with stored spike telemetry or run a scenario that emits tail events.
        </div>
      ) : (
        <>
          <div style={{ display: 'flex', gap: 10, marginBottom: 16, flexWrap: 'wrap' }}>
            {classes.map((cls) => (
              <button
                key={cls}
                onClick={() => setVisible((v) => ({ ...v, [cls]: !v[cls] }))}
                style={{
                  padding: '5px 12px',
                  borderRadius: 6,
                  border: `2px solid ${colorFor(cls)}`,
                  background: visible[cls] ? `${colorFor(cls)}33` : 'transparent',
                  color: visible[cls] ? colorFor(cls) : '#6c7086',
                  fontSize: 12,
                  cursor: 'pointer',
                  fontWeight: 600,
                }}
              >
                {labelFor(cls)} ({data.by_class[cls] ?? 0})
              </button>
            ))}
          </div>

          <div style={{ background: '#181825', border: '1px solid #313244', borderRadius: 8, padding: 14, marginBottom: 16 }}>
            <div style={{ color: '#6c7086', fontSize: 12, marginBottom: 10 }}>Legend</div>
            <div style={{ color: '#6c7086', fontSize: 12, lineHeight: 1.5, marginBottom: 10 }}>
              Classifications are mutually exclusive. Precedence is allocator pressure, OS interference, queue backlog, match pathology, then deterministic fallback.
            </div>
            <div style={{ display: 'flex', gap: 14, flexWrap: 'wrap' }}>
              {classes.map((cls) => {
                const count = data.by_class[cls] ?? 0;
                const pct = data.total_spikes > 0 ? (count / data.total_spikes) * 100 : 0;
                return (
                  <div key={cls} style={{ display: 'flex', alignItems: 'center', gap: 8, color: '#a6adc8', fontSize: 12 }}>
                    <span style={{ width: 10, height: 10, borderRadius: 2, background: colorFor(cls), display: 'inline-block' }} />
                    <span>{labelFor(cls)}</span>
                    <span style={{ color: '#6c7086' }}>{count.toLocaleString()} / {pct.toFixed(1)}%</span>
                  </div>
                );
              })}
            </div>
          </div>

          <div style={{ background: '#181825', borderRadius: 10, padding: 20, marginBottom: 20 }}>
            <ResponsiveContainer width="100%" height={340}>
              <ScatterChart margin={{ top: 10, right: 30, left: 20, bottom: 20 }}>
                <CartesianGrid strokeDasharray="3 3" stroke="#313244" />
                <XAxis
                  dataKey="x"
                  type="number"
                  name="Order Index"
                  tick={{ fill: '#6c7086', fontSize: 11 }}
                  label={{ value: 'Order Index', position: 'insideBottomRight', fill: '#6c7086', fontSize: 12 }}
                />
                <YAxis
                  dataKey="y"
                  type="number"
                  name="Latency (us)"
                  tick={{ fill: '#6c7086', fontSize: 11 }}
                  label={{ value: 'Latency (us)', angle: -90, position: 'insideLeft', fill: '#6c7086', fontSize: 12 }}
                />
                <Tooltip content={<SpikeTooltip />} />
                {classes.filter((cls) => visible[cls]).map((cls) => (
                  <Scatter
                    key={cls}
                    name={labelFor(cls)}
                    data={byClass[cls]}
                    fill={colorFor(cls)}
                    opacity={0.8}
                    onClick={(d: { spike: SpikeOut }) => setSelected(d.spike)}
                  />
                ))}
              </ScatterChart>
            </ResponsiveContainer>
          </div>

          {selected && (
            <div style={{ background: '#181825', borderRadius: 10, padding: 20, maxWidth: 500 }}>
              <div style={{ display: 'flex', justifyContent: 'space-between', marginBottom: 12 }}>
                <h3 style={{ color: colorFor(selected.spike_class ?? 'UNKNOWN'), fontSize: 15 }}>
                  {labelFor(selected.spike_class ?? 'UNKNOWN')} Detail
                </h3>
                <button
                  onClick={() => setSelected(null)}
                  style={{ background: 'none', border: 'none', color: '#6c7086', cursor: 'pointer', fontSize: 18 }}
                >
                  x
                </button>
              </div>
              <table style={{ width: '100%', fontSize: 13, borderCollapse: 'collapse' }}>
                <tbody>
                  {[
                    ['Order ID', selected.order_id.toLocaleString()],
                    ['Total', fmt(selected.total_ns)],
                    ['Queue Wait', fmt(selected.queue_wait_ns ?? 0)],
                    ['Match', fmt(selected.match_ns ?? 0)],
                    ['Queue Depth', selected.queue_depth ?? '-'],
                    ['Best Bid', selected.best_bid ?? '-'],
                    ['Best Ask', selected.best_ask ?? '-'],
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

          <div style={{ background: '#181825', borderRadius: 8, padding: 18 }}>
            <div style={{ display: 'flex', justifyContent: 'space-between', gap: 12, flexWrap: 'wrap', alignItems: 'center', marginBottom: 10 }}>
              <h3 style={{ color: '#cba6f7', fontSize: 15, margin: 0 }}>Spike Table</h3>
              <div style={{ display: 'flex', gap: 8, flexWrap: 'wrap' }}>
                {[
                  ['latency', 'Latency'],
                  ['order', 'Order'],
                  ['classification', 'Classification'],
                ].map(([key, label]) => (
                  <button
                    key={key}
                    onClick={() => setSortKey(key as SortKey)}
                    style={{
                      border: `1px solid ${sortKey === key ? '#89b4fa' : '#45475a'}`,
                      background: sortKey === key ? '#89b4fa22' : 'transparent',
                      color: sortKey === key ? '#89b4fa' : '#a6adc8',
                      borderRadius: 6,
                      padding: '5px 9px',
                      fontSize: 12,
                      cursor: 'pointer',
                    }}
                  >
                    Sort by {label}
                  </button>
                ))}
              </div>
            </div>
            <div style={{ color: '#6c7086', fontSize: 12, marginBottom: 10 }}>
              Order ID is the timestamp proxy. Thread and CPU core are not stored on spike rows, so this table does not fabricate them.
            </div>
            <div style={{ maxWidth: '100%', overflowX: 'auto' }}>
              <table style={{ width: '100%', minWidth: 720, borderCollapse: 'collapse', fontSize: 12 }}>
                <thead>
                  <tr style={{ color: '#6c7086', textAlign: 'left' }}>
                    {['Spike', 'Order', 'Latency', 'Reason', 'Captured Path', 'Classification'].map(h => (
                      <th key={h} style={{ padding: '6px 8px', borderBottom: '1px solid #313244' }}>{h}</th>
                    ))}
                  </tr>
                </thead>
                <tbody>
                  {sortedSpikes.slice(0, 40).map((sp, idx) => {
                    const cls = sp.spike_class ?? 'UNKNOWN';
                    const reason = cls === 'OS_INTERFERENCE'
                      ? 'scheduler/host interference candidate'
                      : cls === 'QUEUE_BACKLOG'
                        ? 'queue wait dominates'
                        : cls === 'MATCH_PATHOLOGY'
                          ? 'book traversal dominates'
                          : cls === 'ALLOCATOR_STALL'
                            ? 'pool/allocator pressure'
                            : 'unclassified tail event';
                    return (
                      <tr key={sp.spike_id} onClick={() => setSelected(sp)} style={{ borderBottom: '1px solid #313244', cursor: 'pointer' }}>
                        <td style={{ padding: '6px 8px', color: '#89b4fa' }}>#{idx + 1}</td>
                        <td style={{ padding: '6px 8px', color: '#cdd6f4' }}>{sp.order_id.toLocaleString()}</td>
                        <td style={{ padding: '6px 8px', color: '#f9e2af' }}>{fmt(sp.total_ns)}</td>
                        <td style={{ padding: '6px 8px', color: '#a6adc8' }}>{reason}</td>
                        <td style={{ padding: '6px 8px', color: '#a6adc8' }}>matching path, core not captured</td>
                        <td style={{ padding: '6px 8px', color: colorFor(cls), fontWeight: 700 }}>{labelFor(cls)}</td>
                      </tr>
                    );
                  })}
                </tbody>
              </table>
            </div>
          </div>
        </>
      )}
    </div>
  );
}

function SpikeTooltip({ active, payload }: { active?: boolean; payload?: { payload: { spike: SpikeOut } }[] }) {
  if (!active || !payload?.length) return null;
  const sp = payload[0].payload.spike;
  const cls = sp.spike_class ?? 'UNKNOWN';
  return (
    <div style={{ background: '#1e1e2e', border: '1px solid #45475a', borderRadius: 8, padding: '10px 14px', fontSize: 12, color: '#cdd6f4' }}>
      <div style={{ color: colorFor(cls), fontWeight: 700, marginBottom: 4 }}>{labelFor(cls)}</div>
      <div>Order: {sp.order_id.toLocaleString()}</div>
      <div>Total: {fmt(sp.total_ns)}</div>
      <div>Queue: {fmt(sp.queue_wait_ns ?? 0)}</div>
      <div>Match: {fmt(sp.match_ns ?? 0)}</div>
    </div>
  );
}
