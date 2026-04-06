import { useState, useEffect } from 'react';
import {
  LineChart, Line, XAxis, YAxis, Tooltip, CartesianGrid,
  ResponsiveContainer, AreaChart, Area,
} from 'recharts';
import { getSpikes, SpikesResponse } from '../api/client';

interface Props { runId: number }

export default function MicrostructureView({ runId }: Props) {
  const [data,  setData]  = useState<SpikesResponse | null>(null);
  const [error, setError] = useState('');

  useEffect(() => {
    if (!runId) return;
    getSpikes(runId, 5000)
      .then(setData)
      .catch(e => setError(e.message));
  }, [runId]);

  if (error) return <div style={{ padding: 24, color: '#f38ba8' }}>Error: {error}</div>;
  if (!data) return <div style={{ padding: 24, color: '#6c7086' }}>Select a run ID.</div>;

  const spikes = data.spikes;
  if (spikes.length === 0)
    return <div style={{ padding: 24, color: '#6c7086' }}>No spike data available for microstructure view.</div>;

  // ── Spread over time: sample best_ask - best_bid every SAMPLE_N spikes ──
  const SAMPLE_N = Math.max(1, Math.floor(spikes.length / 200));
  const spreadData = spikes
    .filter((_, i) => i % SAMPLE_N === 0)
    .map(sp => ({
      order: sp.order_id,
      spread: ((sp.best_ask ?? 0) - (sp.best_bid ?? 0)),
    }))
    .filter(d => d.spread >= 0 && d.spread < 1000);

  // ── Order flow imbalance: rolling buy_vol - sell_vol (approximated from spike context) ──
  // We use queue_depth as a rough proxy for directional pressure
  const WINDOW = 20;
  const ofiData = spikes
    .filter((_, i) => i % SAMPLE_N === 0)
    .map((sp, i, arr) => {
      const slice = arr.slice(Math.max(0, i - WINDOW), i + 1);
      const buyPressure  = slice.filter(s => (s.best_bid ?? 0) > (s.best_ask ?? 0) - 10).length;
      const totalPressure = slice.length;
      const imbalance = totalPressure > 0 ? (buyPressure / totalPressure) * 2 - 1 : 0;
      return { order: sp.order_id, imbalance };
    });

  return (
    <div style={{ padding: 24 }}>
      <h2 style={{ color: '#89b4fa', marginBottom: 4 }}>📈 Microstructure View</h2>
      <p style={{ color: '#6c7086', fontSize: 13, marginBottom: 20 }}>
        Run #{runId} · derived from {spikes.length} spike snapshots
      </p>

      {/* Spread over time */}
      <div style={{ background: '#181825', borderRadius: 10, padding: 20, marginBottom: 20 }}>
        <h3 style={{ color: '#cba6f7', fontSize: 15, marginBottom: 12 }}>
          Bid-Ask Spread Over Time (ticks)
        </h3>
        <ResponsiveContainer width="100%" height={220}>
          <AreaChart data={spreadData} margin={{ top: 5, right: 20, left: 10, bottom: 5 }}>
            <CartesianGrid strokeDasharray="3 3" stroke="#313244" />
            <XAxis dataKey="order" tick={{ fill: '#6c7086', fontSize: 10 }}
              tickFormatter={v => (v / 1000).toFixed(0) + 'K'} />
            <YAxis tick={{ fill: '#6c7086', fontSize: 10 }} />
            <Tooltip
              contentStyle={{ background: '#1e1e2e', border: '1px solid #45475a', borderRadius: 8 }}
              labelFormatter={v => `Order ${Number(v).toLocaleString()}`}
            />
            <Area type="monotone" dataKey="spread" stroke="#89b4fa" fill="#89b4fa22"
              strokeWidth={1.5} dot={false} name="Spread (ticks)" />
          </AreaChart>
        </ResponsiveContainer>
      </div>

      {/* Order flow imbalance */}
      <div style={{ background: '#181825', borderRadius: 10, padding: 20, marginBottom: 20 }}>
        <h3 style={{ color: '#cba6f7', fontSize: 15, marginBottom: 12 }}>
          Order Flow Imbalance (rolling {WINDOW}-spike window)
        </h3>
        <p style={{ color: '#6c7086', fontSize: 12, marginBottom: 8 }}>
          +1.0 = all buy-side pressure · -1.0 = all sell-side pressure
        </p>
        <ResponsiveContainer width="100%" height={200}>
          <AreaChart data={ofiData} margin={{ top: 5, right: 20, left: 10, bottom: 5 }}>
            <CartesianGrid strokeDasharray="3 3" stroke="#313244" />
            <XAxis dataKey="order" tick={{ fill: '#6c7086', fontSize: 10 }}
              tickFormatter={v => (v / 1000).toFixed(0) + 'K'} />
            <YAxis domain={[-1, 1]} tick={{ fill: '#6c7086', fontSize: 10 }} />
            <Tooltip
              contentStyle={{ background: '#1e1e2e', border: '1px solid #45475a', borderRadius: 8 }}
              labelFormatter={v => `Order ${Number(v).toLocaleString()}`}
              formatter={(v: number) => [v.toFixed(3), 'Imbalance']}
            />
            <Area type="monotone" dataKey="imbalance" stroke="#a6e3a1" fill="#a6e3a122"
              strokeWidth={1.5} dot={false} name="OFI" />
          </AreaChart>
        </ResponsiveContainer>
      </div>

      {/* Class summary cards */}
      <div style={{ background: '#181825', borderRadius: 10, padding: 20 }}>
        <h3 style={{ color: '#cba6f7', fontSize: 15, marginBottom: 14 }}>Spike Class Summary</h3>
        <div style={{ display: 'flex', gap: 12, flexWrap: 'wrap' }}>
          {Object.entries(data.by_class).map(([cls, cnt]) => (
            <div key={cls} style={{
              background: '#1e1e2e', borderRadius: 8, padding: '12px 18px',
              border: '1px solid #313244', minWidth: 160,
            }}>
              <div style={{ color: '#6c7086', fontSize: 11, marginBottom: 4 }}>{cls}</div>
              <div style={{ color: '#cdd6f4', fontSize: 22, fontWeight: 700 }}>{cnt}</div>
              <div style={{ color: '#6c7086', fontSize: 11 }}>
                {data.total_spikes > 0 ? ((cnt / data.total_spikes) * 100).toFixed(1) : 0}% of spikes
              </div>
            </div>
          ))}
        </div>
      </div>
    </div>
  );
}
