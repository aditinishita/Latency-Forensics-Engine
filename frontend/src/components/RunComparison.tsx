import { useState } from 'react';
import {
  BarChart, Bar, XAxis, YAxis, Tooltip, CartesianGrid,
  ResponsiveContainer, Cell, Legend,
} from 'recharts';
import { compareRuns, getMetrics, getSpikes, CompareOut, MetricOut, SpikesResponse } from '../api/client';

export default function RunComparison() {
  const [runA, setRunA] = useState(1);
  const [runB, setRunB] = useState(2);
  const [cmp,     setCmp]     = useState<CompareOut | null>(null);
  const [metricsA, setMetricsA] = useState<MetricOut | null>(null);
  const [metricsB, setMetricsB] = useState<MetricOut | null>(null);
  const [spikesA,  setSpikesA]  = useState<SpikesResponse | null>(null);
  const [spikesB,  setSpikesB]  = useState<SpikesResponse | null>(null);
  const [loading, setLoading]  = useState(false);
  const [error,   setError]    = useState('');

  const handleCompare = async () => {
    setLoading(true);
    setError('');
    try {
      const [c, ma, mb, sa, sb] = await Promise.all([
        compareRuns(runA, runB),
        getMetrics(runA),
        getMetrics(runB),
        getSpikes(runA, 2000),
        getSpikes(runB, 2000),
      ]);
      setCmp(c);
      setMetricsA(ma);
      setMetricsB(mb);
      setSpikesA(sa);
      setSpikesB(sb);
    } catch (e: unknown) {
      const err = e instanceof Error ? e.message : String(e);
      setError(err);
    } finally {
      setLoading(false);
    }
  };

  const fmt = (ns: number | undefined) => {
    if (ns == null) return '—';
    return ns >= 1000 ? `${(ns / 1000).toFixed(1)} µs` : `${ns} ns`;
  };

  const significant = cmp?.conclusion === 'SIGNIFICANT';
  const degraded    = false; // would check env_quality from run records

  // Percentile comparison data
  const pctRows: { pct: string; a: number; b: number }[] = metricsA && metricsB ? [
    { pct: 'p50',  a: metricsA.p50_ns ?? 0,  b: metricsB.p50_ns ?? 0  },
    { pct: 'p90',  a: metricsA.p90_ns ?? 0,  b: metricsB.p90_ns ?? 0  },
    { pct: 'p99',  a: metricsA.p99_ns ?? 0,  b: metricsB.p99_ns ?? 0  },
    { pct: 'p999', a: metricsA.p999_ns ?? 0, b: metricsB.p999_ns ?? 0 },
  ] : [];

  // Spike class comparison
  const ALL_CLASSES = ['OS_INTERFERENCE','QUEUE_BACKLOG','MATCH_PATHOLOGY','ALLOCATOR_STALL','UNKNOWN'];
  const spikeCompData = ALL_CLASSES.map(cls => ({
    cls: cls.replace('_', ' '),
    runA: spikesA?.by_class[cls] ?? 0,
    runB: spikesB?.by_class[cls] ?? 0,
  }));

  return (
    <div style={{ padding: 24 }}>
      <h2 style={{ color: '#89b4fa', marginBottom: 16 }}>⚖ A/B Run Comparison</h2>

      {/* Controls */}
      <div style={{ display: 'flex', gap: 16, alignItems: 'center', marginBottom: 20 }}>
        {[['Run A', runA, setRunA], ['Run B', runB, setRunB]].map(([label, val, setter]) => (
          <div key={label as string} style={{ display: 'flex', alignItems: 'center', gap: 8 }}>
            <span style={{ color: '#6c7086', fontSize: 13 }}>{label as string}</span>
            <input type="number" value={val as number}
              onChange={e => (setter as (v: number) => void)(parseInt(e.target.value) || 1)}
              style={{
                width: 80, background: '#1e1e2e', border: '1px solid #45475a',
                borderRadius: 6, color: '#cdd6f4', padding: '6px 8px', fontSize: 14,
              }}
            />
          </div>
        ))}
        <button
          onClick={handleCompare}
          disabled={loading}
          style={{
            padding: '8px 22px', borderRadius: 8, border: 'none',
            background: loading ? '#45475a' : '#89b4fa',
            color: '#1e1e2e', fontWeight: 700, fontSize: 14, cursor: loading ? 'not-allowed' : 'pointer',
          }}
        >
          {loading ? 'Comparing...' : '▶ Compare'}
        </button>
      </div>

      {error && <div style={{ color: '#f38ba8', marginBottom: 16, fontSize: 13 }}>Error: {error}</div>}

      {cmp && (
        <>
          {/* Statistical verdict banner */}
          <div style={{
            background: significant && !degraded ? '#a6e3a122' : '#31324422',
            border: `2px solid ${significant && !degraded ? '#a6e3a1' : '#45475a'}`,
            borderRadius: 10, padding: '14px 20px', marginBottom: 20,
            opacity: degraded ? 0.5 : 1,
          }}>
            <div style={{ display: 'flex', gap: 32, alignItems: 'center' }}>
              <div>
                <div style={{ color: '#6c7086', fontSize: 12, marginBottom: 2 }}>Verdict</div>
                <div style={{
                  fontSize: 20, fontWeight: 700,
                  color: significant ? '#a6e3a1' : '#f38ba8',
                }}>
                  {degraded ? '⚠ INCONCLUSIVE (DEGRADED env)' : cmp.conclusion}
                </div>
              </div>
              <div>
                <div style={{ color: '#6c7086', fontSize: 12, marginBottom: 2 }}>Δ p99</div>
                <div style={{ color: '#cdd6f4', fontSize: 16, fontWeight: 600 }}>
                  {cmp.delta_p99_ns != null ? `${cmp.delta_p99_ns > 0 ? '+' : ''}${cmp.delta_p99_ns} ns` : '—'}
                </div>
              </div>
              <div>
                <div style={{ color: '#6c7086', fontSize: 12, marginBottom: 2 }}>SNR</div>
                <div style={{ color: '#cdd6f4', fontSize: 16, fontWeight: 600 }}>
                  {cmp.snr?.toFixed(2) ?? '—'}
                  <span style={{ color: cmp.snr && cmp.snr > 2 ? '#a6e3a1' : '#f38ba8', fontSize: 12, marginLeft: 6 }}>
                    {cmp.snr && cmp.snr > 2 ? '(> 2.0 ✓)' : '(≤ 2.0 ✗)'}
                  </span>
                </div>
              </div>
              <div>
                <div style={{ color: '#6c7086', fontSize: 12, marginBottom: 2 }}>Welch p</div>
                <div style={{ color: '#cdd6f4', fontSize: 16, fontWeight: 600 }}>
                  {cmp.welch_p?.toFixed(4) ?? '—'}
                  <span style={{ color: cmp.welch_p && cmp.welch_p < 0.01 ? '#a6e3a1' : '#f38ba8', fontSize: 12, marginLeft: 6 }}>
                    {cmp.welch_p && cmp.welch_p < 0.01 ? '(< 0.01 ✓)' : '(≥ 0.01 ✗)'}
                  </span>
                </div>
              </div>
            </div>
          </div>

          <div style={{ display: 'flex', gap: 16, marginBottom: 20 }}>
            {/* Side-by-side percentile ladder */}
            <div style={{ background: '#181825', borderRadius: 10, padding: 20, flex: 1, opacity: degraded ? 0.4 : 1 }}>
              <h3 style={{ color: '#cba6f7', fontSize: 15, marginBottom: 12 }}>Percentile Ladder</h3>
              <table style={{ width: '100%', fontSize: 13, borderCollapse: 'collapse' }}>
                <thead>
                  <tr style={{ color: '#6c7086', borderBottom: '1px solid #313244' }}>
                    <th style={{ padding: '5px 8px', textAlign: 'left' }}>Pct</th>
                    <th style={{ padding: '5px 8px', textAlign: 'right', color: '#89b4fa' }}>Run A ({runA})</th>
                    <th style={{ padding: '5px 8px', textAlign: 'right', color: '#cba6f7' }}>Run B ({runB})</th>
                    <th style={{ padding: '5px 8px', textAlign: 'right' }}>Δ</th>
                  </tr>
                </thead>
                <tbody>
                  {pctRows.map(({ pct, a, b }) => {
                    const delta = b - a;
                    return (
                      <tr key={pct} style={{ borderBottom: '1px solid #313244' }}>
                        <td style={{ padding: '5px 8px', color: '#6c7086', fontWeight: 600 }}>{pct}</td>
                        <td style={{ padding: '5px 8px', color: '#cdd6f4', textAlign: 'right' }}>{fmt(a)}</td>
                        <td style={{ padding: '5px 8px', color: '#cdd6f4', textAlign: 'right' }}>{fmt(b)}</td>
                        <td style={{
                          padding: '5px 8px', textAlign: 'right',
                          color: delta > 0 ? '#f38ba8' : delta < 0 ? '#a6e3a1' : '#6c7086',
                        }}>
                          {delta > 0 ? '+' : ''}{fmt(Math.abs(delta))}
                        </td>
                      </tr>
                    );
                  })}
                </tbody>
              </table>
            </div>

            {/* Spike class stacked bar */}
            <div style={{ background: '#181825', borderRadius: 10, padding: 20, flex: 1, opacity: degraded ? 0.4 : 1 }}>
              <h3 style={{ color: '#cba6f7', fontSize: 15, marginBottom: 12 }}>Spike Class Breakdown</h3>
              <ResponsiveContainer width="100%" height={200}>
                <BarChart data={spikeCompData} margin={{ top: 5, right: 10, left: 0, bottom: 40 }}>
                  <CartesianGrid strokeDasharray="3 3" stroke="#313244" />
                  <XAxis dataKey="cls" tick={{ fill: '#6c7086', fontSize: 9 }} angle={-25} textAnchor="end" />
                  <YAxis tick={{ fill: '#6c7086', fontSize: 10 }} />
                  <Tooltip
                    contentStyle={{ background: '#1e1e2e', border: '1px solid #45475a', borderRadius: 8 }}
                  />
                  <Legend wrapperStyle={{ fontSize: 12, color: '#6c7086' }} />
                  <Bar dataKey="runA" name={`Run ${runA}`} fill="#89b4fa" opacity={0.8} />
                  <Bar dataKey="runB" name={`Run ${runB}`} fill="#cba6f7" opacity={0.8} />
                </BarChart>
              </ResponsiveContainer>
            </div>
          </div>
        </>
      )}
    </div>
  );
}
