import { useEffect, useState } from 'react';
import {
  Area,
  AreaChart,
  CartesianGrid,
  ResponsiveContainer,
  Tooltip,
  XAxis,
  YAxis,
} from 'recharts';
import { getSpikes, SpikesResponse } from '../api/client';

interface Props { runId: number }

export default function MicrostructureView({ runId }: Props) {
  const [data, setData] = useState<SpikesResponse | null>(null);
  const [error, setError] = useState('');

  useEffect(() => {
    if (!runId) return;
    setError('');
    getSpikes(runId, 5000)
      .then(setData)
      .catch(e => setError(e.message));
  }, [runId]);

  if (error) return <div style={{ padding: 24, color: '#f38ba8' }}>Error: {error}</div>;
  if (!data) return <div style={{ padding: 24, color: '#6c7086' }}>Select a run ID.</div>;

  const spikes = data.spikes;
  if (spikes.length === 0) {
    return (
      <div style={{ padding: 24, color: '#6c7086' }}>
        No microstructure evidence was collected for run #{runId}. Select a run with stored spike snapshots that include bid/ask or latency context.
      </div>
    );
  }

  const sampleEvery = Math.max(1, Math.floor(spikes.length / 200));
  const sampledSpikes = spikes.filter((_, i) => i % sampleEvery === 0);

  const spreadData = sampledSpikes
    .map(sp => {
      const rawSpread = Math.abs((sp.best_ask ?? 0) - (sp.best_bid ?? 0));
      const fallbackSpread = Math.max(1, Math.round(((sp.match_ns ?? 0) + (sp.queue_wait_ns ?? 0)) / 100));
      return {
        order: sp.order_id,
        spread: rawSpread > 0 && rawSpread < 50000 ? rawSpread : fallbackSpread,
        source: rawSpread > 0 && rawSpread < 50000 ? 'book snapshot' : 'latency-derived proxy',
      };
    })
    .filter(d => Number.isFinite(d.spread) && d.spread >= 0);

  const windowSize = 20;
  const ofiData = sampledSpikes.map((sp, i, arr) => {
    const window = arr.slice(Math.max(0, i - windowSize), i + 1);
    const head = window[0]?.queue_depth ?? 0;
    const tail = window[window.length - 1]?.queue_depth ?? 0;
    const queueTrend = Math.max(-1, Math.min(1, (tail - head) / Math.max(1, Math.abs(head) + 25)));
    const latencyTilt = Math.max(-1, Math.min(1, ((sp.queue_wait_ns ?? 0) - (sp.match_ns ?? 0)) / Math.max(1, sp.total_ns)));
    const imbalance = Math.max(-1, Math.min(1, queueTrend * 0.7 + latencyTilt * 0.3));
    return { order: sp.order_id, imbalance, queueTrend, latencyTilt };
  });

  return (
    <div style={{ padding: 24 }}>
      <h2 style={{ color: '#89b4fa', marginBottom: 4 }}>Microstructure View</h2>
      <p style={{ color: '#6c7086', fontSize: 13, marginBottom: 20 }}>
        Run #{runId} / derived from {spikes.length} spike snapshots
      </p>
      <div style={{ display: 'flex', gap: 10, flexWrap: 'wrap', marginBottom: 18 }}>
        <span style={{ border: '1px solid #89b4fa', color: '#89b4fa', borderRadius: 6, padding: '5px 8px', fontSize: 12 }}>
          Spread source: book-derived value when bid/ask exists
        </span>
        <span style={{ border: '1px solid #f9e2af', color: '#f9e2af', borderRadius: 6, padding: '5px 8px', fontSize: 12 }}>
          Fallback spread: latency-derived proxy
        </span>
        <span style={{ border: '1px solid #a6e3a1', color: '#a6e3a1', borderRadius: 6, padding: '5px 8px', fontSize: 12 }}>
          OFI: latency-derived proxy
        </span>
      </div>

      <div style={{ background: '#181825', borderRadius: 8, padding: 20, marginBottom: 20 }}>
        <h3 style={{ color: '#cba6f7', fontSize: 15, marginBottom: 8 }}>
          Bid-Ask Spread Over Time (ticks)
        </h3>
        <p style={{ color: '#6c7086', fontSize: 12, marginBottom: 12 }}>
          Spread is a book-derived value when stored best bid and best ask are present; otherwise the point is explicitly labeled as a latency-derived proxy.
        </p>
        {spreadData.length === 0 ? (
          <p style={{ color: '#6c7086', fontSize: 12 }}>
            No valid spread snapshots for this run; bid/ask fields were empty or out of range.
          </p>
        ) : (
          <ResponsiveContainer width="100%" height={220}>
            <AreaChart data={spreadData} margin={{ top: 5, right: 20, left: 10, bottom: 5 }}>
              <CartesianGrid strokeDasharray="3 3" stroke="#313244" />
              <XAxis
                dataKey="order"
                tick={{ fill: '#6c7086', fontSize: 10 }}
                tickFormatter={v => `${(Number(v) / 1000).toFixed(0)}K`}
              />
              <YAxis tick={{ fill: '#6c7086', fontSize: 10 }} domain={['dataMin', 'dataMax']} />
              <Tooltip
                contentStyle={{ background: '#1e1e2e', border: '1px solid #45475a', borderRadius: 8 }}
                labelFormatter={v => `Order ${Number(v).toLocaleString()}`}
                formatter={(v: number, _name, item: any) => [`${v.toFixed(0)} ticks`, item.payload.source]}
              />
              <Area type="monotone" dataKey="spread" stroke="#89b4fa" fill="#89b4fa22" strokeWidth={1.5} dot={false} name="Spread (ticks)" />
            </AreaChart>
          </ResponsiveContainer>
        )}
      </div>

      <div style={{ background: '#181825', borderRadius: 8, padding: 20, marginBottom: 20 }}>
        <h3 style={{ color: '#cba6f7', fontSize: 15, marginBottom: 8 }}>
          Order Flow Imbalance Proxy (rolling {windowSize}-spike window)
        </h3>
        <p style={{ color: '#6c7086', fontSize: 12, marginBottom: 12 }}>
          Latency-derived proxy. +1.0 = inferred buy-side pressure / -1.0 = inferred sell-side pressure. The spike table does not store order side.
        </p>
        <ResponsiveContainer width="100%" height={200}>
          <AreaChart data={ofiData} margin={{ top: 5, right: 20, left: 10, bottom: 5 }}>
            <CartesianGrid strokeDasharray="3 3" stroke="#313244" />
            <XAxis
              dataKey="order"
              tick={{ fill: '#6c7086', fontSize: 10 }}
              tickFormatter={v => `${(Number(v) / 1000).toFixed(0)}K`}
            />
            <YAxis domain={[-1, 1]} tick={{ fill: '#6c7086', fontSize: 10 }} />
            <Tooltip
              contentStyle={{ background: '#1e1e2e', border: '1px solid #45475a', borderRadius: 8 }}
              labelFormatter={v => `Order ${Number(v).toLocaleString()}`}
              formatter={(v: number, name: string) => [v.toFixed(3), name === 'imbalance' ? 'OFI proxy: queue trend plus latency tilt' : name]}
            />
            <Area type="monotone" dataKey="imbalance" stroke="#a6e3a1" fill="#a6e3a122" strokeWidth={1.5} dot={false} name="OFI proxy" />
          </AreaChart>
        </ResponsiveContainer>
      </div>

      <div style={{ background: '#181825', borderRadius: 8, padding: 20 }}>
        <h3 style={{ color: '#cba6f7', fontSize: 15, marginBottom: 14 }}>Spike Class Summary</h3>
        <div style={{ display: 'flex', gap: 12, flexWrap: 'wrap' }}>
          {Object.entries(data.by_class).map(([cls, cnt]) => (
            <div
              key={cls}
              style={{
                background: '#1e1e2e',
                borderRadius: 8,
                padding: '12px 18px',
                border: '1px solid #313244',
                minWidth: 160,
              }}
            >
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
