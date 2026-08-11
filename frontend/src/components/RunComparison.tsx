import { useEffect, useState } from 'react';
import { Bar, BarChart, CartesianGrid, Legend, ResponsiveContainer, Tooltip, XAxis, YAxis } from 'recharts';
import { compareRuns, CompareOut, getMetrics, getRun, getSpikes, MetricOut, RunOut, SpikesResponse } from '../api/client';

export default function RunComparison({ currentRunId }: { currentRunId: number }) {
  const initialA = Math.max(1, currentRunId - 1);
  const [runA, setRunA] = useState(initialA);
  const [runB, setRunB] = useState(currentRunId);
  const [cmp, setCmp] = useState<CompareOut | null>(null);
  const [metricsA, setMetricsA] = useState<MetricOut | null>(null);
  const [metricsB, setMetricsB] = useState<MetricOut | null>(null);
  const [runAInfo, setRunAInfo] = useState<RunOut | null>(null);
  const [runBInfo, setRunBInfo] = useState<RunOut | null>(null);
  const [spikesA, setSpikesA] = useState<SpikesResponse | null>(null);
  const [spikesB, setSpikesB] = useState<SpikesResponse | null>(null);
  const [loading, setLoading] = useState(false);
  const [error, setError] = useState('');

  useEffect(() => {
    setRunA(Math.max(1, currentRunId - 1));
    setRunB(currentRunId);
    setCmp(null);
    setMetricsA(null);
    setMetricsB(null);
    setRunAInfo(null);
    setRunBInfo(null);
    setSpikesA(null);
    setSpikesB(null);
  }, [currentRunId]);

  const handleCompare = async () => {
    setLoading(true);
    setError('');
    try {
      const [c, ma, mb, sa, sb, ra, rb] = await Promise.all([
        compareRuns(runA, runB),
        getMetrics(runA),
        getMetrics(runB),
        getSpikes(runA, 2000),
        getSpikes(runB, 2000),
        getRun(runA),
        getRun(runB),
      ]);
      setCmp(c);
      setMetricsA(ma);
      setMetricsB(mb);
      setSpikesA(sa);
      setSpikesB(sb);
      setRunAInfo(ra);
      setRunBInfo(rb);
    } catch (e) {
      setError(e instanceof Error ? e.message : String(e));
    } finally {
      setLoading(false);
    }
  };

  const fmt = (ns: number | undefined) => {
    if (ns == null) return '-';
    return ns >= 1000 ? `${(ns / 1000).toFixed(1)} us` : `${ns} ns`;
  };

  const fmtSigned = (ns: number | undefined) => {
    if (ns == null) return '-';
    const sign = ns > 0 ? '+' : ns < 0 ? '-' : '';
    return `${sign}${fmt(Math.abs(ns))}`;
  };

  const pctRows = metricsA && metricsB ? [
    { pct: 'p50', a: metricsA.p50_ns ?? 0, b: metricsB.p50_ns ?? 0 },
    { pct: 'p90', a: metricsA.p90_ns ?? 0, b: metricsB.p90_ns ?? 0 },
    { pct: 'p99', a: metricsA.p99_ns ?? 0, b: metricsB.p99_ns ?? 0 },
    { pct: 'p999', a: metricsA.p999_ns ?? 0, b: metricsB.p999_ns ?? 0 },
  ] : [];

  const spikeCompData = ['OS_INTERFERENCE', 'QUEUE_BACKLOG', 'MATCH_PATHOLOGY', 'ALLOCATOR_STALL', 'UNKNOWN'].map((cls) => ({
    cls: cls.replace('_', ' '),
    runA: spikesA?.by_class[cls] ?? 0,
    runB: spikesB?.by_class[cls] ?? 0,
  }));
  const noSpikeClassesObserved = spikeCompData.every(row => row.runA === 0 && row.runB === 0);
  const contributorData = spikeCompData.map(row => {
    const delta = row.runB - row.runA;
    return {
      name: row.cls,
      delta,
      weight: Math.abs(delta),
    };
  }).sort((a, b) => b.weight - a.weight);
  const totalContributorWeight = contributorData.reduce((sum, row) => sum + row.weight, 0) || 1;
  const confidencePct = cmp?.confidence === 'High' ? 85 : cmp?.confidence === 'Medium' ? 58 : cmp ? 25 : 0;

  const likelySignificant = cmp?.conclusion.startsWith('LIKELY_SIGNIFICANT') ?? false;
  const throughputDelta = (metricsB?.throughput ?? 0) - (metricsA?.throughput ?? 0);
  const rejectRateA = runAInfo ? ((runAInfo.risk_rejects ?? 0) / Math.max(1, runAInfo.num_orders)) * 100 : 0;
  const rejectRateB = runBInfo ? ((runBInfo.risk_rejects ?? 0) / Math.max(1, runBInfo.num_orders)) * 100 : 0;
  const spikeDelta = (spikesB?.total_spikes ?? 0) - (spikesA?.total_spikes ?? 0);
  const throughputRatio = (metricsA?.throughput ?? 0) > 0 && (metricsB?.throughput ?? 0) > 0
    ? (metricsB?.throughput ?? 0) / (metricsA?.throughput ?? 1)
    : null;
  const spikeRatio = (spikesA?.total_spikes ?? 0) > 0 && (spikesB?.total_spikes ?? 0) > 0
    ? (spikesB?.total_spikes ?? 0) / (spikesA?.total_spikes ?? 1)
    : null;
  const throughputRatioText = throughputRatio
    ? throughputRatio >= 1
      ? `${throughputRatio.toFixed(1)}x Run A`
      : `${(1 / throughputRatio).toFixed(1)}x lower than Run A`
    : '';
  const spikeRatioText = spikeRatio
    ? spikeRatio >= 1
      ? `${spikeRatio.toFixed(1)}x Run A`
      : `${(1 / spikeRatio).toFixed(1)}x reduction`
    : '';
  const evidenceBullets = cmp ? [
    `Latency p99 ${cmp.delta_p99_ns && cmp.delta_p99_ns > 0 ? 'increased' : cmp.delta_p99_ns && cmp.delta_p99_ns < 0 ? 'improved' : 'unchanged'} by ${fmtSigned(cmp.delta_p99_ns)}.`,
    `Throughput ${throughputDelta > 0 ? 'increased' : throughputDelta < 0 ? 'decreased' : 'unchanged'} by ${throughputDelta.toFixed(0)} orders/sec${throughputRatioText ? ` (${throughputRatioText})` : ''}.`,
    `Spike count ${spikeDelta > 0 ? 'increased' : spikeDelta < 0 ? 'decreased' : 'unchanged'} by ${spikeDelta.toLocaleString()} events${spikeRatioText ? ` (${spikeRatioText})` : ''}.`,
    `Risk reject rate moved from ${rejectRateA.toFixed(3)}% to ${rejectRateB.toFixed(3)}%.`,
    'Kernel evidence is not auto-merged into quick comparison; use Kernel Evidence Correlation for scheduler, IRQ, and page-fault attribution.',
  ] : [];

  return (
    <div style={{ padding: 24 }}>
      <h2 style={{ color: '#89b4fa', marginBottom: 16 }}>A/B Run Comparison</h2>
      <p style={{ color: '#6c7086', fontSize: 13, marginTop: -8, marginBottom: 16 }}>
        Defaults to the selected run against the previous run. The quick API comparison uses one aggregate row per run; repeated native runs are still required for publication-grade statistics.
      </p>

      <div style={{ display: 'flex', gap: 16, alignItems: 'center', marginBottom: 20 }}>
        {[['Run A', runA, setRunA], ['Run B', runB, setRunB]].map(([label, val, setter]) => (
          <div key={label as string} style={{ display: 'flex', alignItems: 'center', gap: 8 }}>
            <span style={{ color: '#6c7086', fontSize: 13 }}>{label as string}</span>
            <input
              type="number"
              value={val as number}
              onChange={(e) => (setter as (v: number) => void)(parseInt(e.target.value) || 1)}
              style={{
                width: 80,
                background: '#1e1e2e',
                border: '1px solid #45475a',
                borderRadius: 6,
                color: '#cdd6f4',
                padding: '6px 8px',
                fontSize: 14,
              }}
            />
          </div>
        ))}
        <button
          onClick={handleCompare}
          disabled={loading}
          style={{
            padding: '8px 22px',
            borderRadius: 8,
            border: 'none',
            background: loading ? '#45475a' : '#89b4fa',
            color: '#1e1e2e',
            fontWeight: 700,
            fontSize: 14,
            cursor: loading ? 'not-allowed' : 'pointer',
          }}
        >
          {loading ? 'Comparing...' : 'Compare'}
        </button>
      </div>

      {error && <div style={{ color: '#f38ba8', marginBottom: 16, fontSize: 13 }}>Error: {error}</div>}

      {cmp && (
        <>
          <div style={{ background: '#f9e2af22', border: '1px solid #f9e2af', color: '#f9e2af', borderRadius: 8, padding: 12, marginBottom: 16, fontSize: 13, lineHeight: 1.5 }}>
            Approximate comparison only: this view compares one aggregate row per run. Treat p-values and confidence intervals as screening signals until repeated native runs confirm the effect.
          </div>

          <div style={{ background: '#181825', border: '1px solid #45475a', borderRadius: 10, padding: 20, marginBottom: 20 }}>
            <div style={{ color: '#6c7086', fontSize: 12, marginBottom: 6 }}>Explainable Verdict Engine</div>
            <div style={{ color: '#cdd6f4', fontSize: 16, lineHeight: 1.5, marginBottom: 8 }}>
              {cmp.verdict ?? cmp.conclusion}
            </div>
            <div style={{ color: '#89b4fa', fontSize: 13, marginBottom: 4 }}>Confidence: {cmp.confidence ?? 'Unknown'}</div>
            <div style={{ background: '#313244', height: 8, borderRadius: 999, overflow: 'hidden', margin: '8px 0 12px', maxWidth: 420 }}>
              <div style={{ width: `${confidencePct}%`, height: '100%', background: cmp.confidence === 'High' ? '#a6e3a1' : cmp.confidence === 'Medium' ? '#f9e2af' : '#f38ba8' }} />
            </div>
            <div style={{ color: '#6c7086', fontSize: 13 }}>{cmp.likely_cause}</div>
            <div style={{ marginTop: 14 }}>
              <div style={{ color: '#6c7086', fontSize: 12, marginBottom: 6 }}>Evidence</div>
              {evidenceBullets.map(item => (
                <div key={item} style={{ color: '#a6adc8', fontSize: 12, lineHeight: 1.6 }}>{item}</div>
              ))}
            </div>
            {cmp.stat_note && <div style={{ color: '#6c7086', fontSize: 12, marginTop: 10 }}>{cmp.stat_note}</div>}
          </div>

          <div
            style={{
              background: likelySignificant ? '#f9e2af22' : '#31324422',
              border: `2px solid ${likelySignificant ? '#f9e2af' : '#45475a'}`,
              borderRadius: 10,
              padding: '14px 20px',
              marginBottom: 20,
            }}
          >
            <div style={{ display: 'flex', gap: 32, alignItems: 'center' }}>
              <Metric label="Verdict" value={cmp.conclusion} color={likelySignificant ? '#f9e2af' : '#f38ba8'} />
              <Metric label="Delta p99" value={fmtSigned(cmp.delta_p99_ns)} />
              <Metric label="Relative p99" value={cmp.p99_change_pct != null ? `${cmp.p99_change_pct > 0 ? '+' : ''}${cmp.p99_change_pct.toFixed(2)}%` : '-'} />
              <Metric label="SNR" value={cmp.snr?.toFixed(2) ?? '-'} />
              <Metric label="Welch p" value={cmp.welch_p?.toFixed(4) ?? '-'} />
              <Metric
                label="Approx 95% CI"
                value={
                  cmp.delta_p99_ci_low_ns != null && cmp.delta_p99_ci_high_ns != null
                    ? `${fmtSigned(cmp.delta_p99_ci_low_ns)} to ${fmtSigned(cmp.delta_p99_ci_high_ns)}`
                    : '-'
                }
              />
            </div>
          </div>

          <div style={{ display: 'flex', gap: 16, marginBottom: 20 }}>
            <div style={{ background: '#181825', borderRadius: 10, padding: 20, flex: 1 }}>
              <h3 style={{ color: '#cba6f7', fontSize: 15, marginBottom: 12 }}>Percentile Ladder</h3>
              <table style={{ width: '100%', fontSize: 13, borderCollapse: 'collapse' }}>
                <thead>
                  <tr style={{ color: '#6c7086', borderBottom: '1px solid #313244' }}>
                    <th style={{ padding: '5px 8px', textAlign: 'left' }}>Pct</th>
                    <th style={{ padding: '5px 8px', textAlign: 'right', color: '#89b4fa' }}>Run A ({runA})</th>
                    <th style={{ padding: '5px 8px', textAlign: 'right', color: '#cba6f7' }}>Run B ({runB})</th>
                    <th style={{ padding: '5px 8px', textAlign: 'right' }}>Delta</th>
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
                        <td style={{ padding: '5px 8px', textAlign: 'right', color: delta > 0 ? '#f38ba8' : delta < 0 ? '#a6e3a1' : '#6c7086' }}>
                          {fmtSigned(delta)}
                        </td>
                      </tr>
                    );
                  })}
                </tbody>
              </table>
            </div>

            <div style={{ background: '#181825', borderRadius: 10, padding: 20, flex: 1 }}>
              <h3 style={{ color: '#cba6f7', fontSize: 15, marginBottom: 12 }}>Spike Class Breakdown</h3>
              {noSpikeClassesObserved ? (
                <div style={{ minHeight: 200, display: 'flex', alignItems: 'center', justifyContent: 'center', border: '1px dashed #45475a', borderRadius: 8, color: '#a6adc8', textAlign: 'center', padding: 18, lineHeight: 1.5 }}>
                  No spike classes observed in either run. Both runs recorded zero tail events, so there is no class distribution to compare.
                </div>
              ) : (
                <ResponsiveContainer width="100%" height={200}>
                  <BarChart data={spikeCompData} margin={{ top: 5, right: 10, left: 0, bottom: 40 }}>
                    <CartesianGrid strokeDasharray="3 3" stroke="#313244" />
                    <XAxis dataKey="cls" tick={{ fill: '#6c7086', fontSize: 9 }} angle={-25} textAnchor="end" />
                    <YAxis tick={{ fill: '#6c7086', fontSize: 10 }} allowDecimals={false} />
                    <Tooltip contentStyle={{ background: '#1e1e2e', border: '1px solid #45475a', borderRadius: 8 }} />
                    <Legend wrapperStyle={{ fontSize: 12, color: '#6c7086' }} />
                    <Bar dataKey="runA" name={`Run ${runA}`} fill="#89b4fa" opacity={0.8} minPointSize={3} />
                    <Bar dataKey="runB" name={`Run ${runB}`} fill="#cba6f7" opacity={0.8} minPointSize={3} />
                  </BarChart>
                </ResponsiveContainer>
              )}
              <table style={{ width: '100%', borderCollapse: 'collapse', fontSize: 12, marginTop: 8 }}>
                <tbody>
                  {spikeCompData.map(row => (
                    <tr key={row.cls} style={{ borderTop: '1px solid #313244' }}>
                      <td style={{ padding: '4px 6px', color: '#a6adc8' }}>{row.cls}</td>
                      <td style={{ padding: '4px 6px', color: '#89b4fa', textAlign: 'right' }}>Run {runA}: {row.runA.toLocaleString()}</td>
                      <td style={{ padding: '4px 6px', color: '#cba6f7', textAlign: 'right' }}>Run {runB}: {row.runB.toLocaleString()}</td>
                    </tr>
                  ))}
                </tbody>
              </table>
            </div>
          </div>

          <div style={{ background: '#181825', borderRadius: 8, padding: 18, marginBottom: 20 }}>
            <h3 style={{ color: '#cba6f7', fontSize: 15, marginTop: 0 }}>Operational Comparison</h3>
            <table style={{ width: '100%', borderCollapse: 'collapse', fontSize: 13 }}>
              <thead>
                <tr style={{ color: '#6c7086', borderBottom: '1px solid #313244' }}>
                  <th style={{ padding: '6px 8px', textAlign: 'left' }}>Metric</th>
                  <th style={{ padding: '6px 8px', textAlign: 'right' }}>Run {runA}</th>
                  <th style={{ padding: '6px 8px', textAlign: 'right' }}>Run {runB}</th>
                  <th style={{ padding: '6px 8px', textAlign: 'right' }}>Delta</th>
                </tr>
              </thead>
              <tbody>
                {[
                  ['Throughput', metricsA?.throughput?.toFixed(0) ?? '-', metricsB?.throughput?.toFixed(0) ?? '-', throughputDelta.toFixed(0)],
                  ['Reject rate', `${rejectRateA.toFixed(3)}%`, `${rejectRateB.toFixed(3)}%`, `${(rejectRateB - rejectRateA).toFixed(3)}%`],
                  ['Spike count', (spikesA?.total_spikes ?? 0).toLocaleString(), (spikesB?.total_spikes ?? 0).toLocaleString(), spikeDelta.toLocaleString()],
                  ['Root-cause distribution', 'see class chart', 'see class chart', 'class deltas below'],
                  ['Kernel evidence', 'open Kernel tab', 'open Kernel tab', 'not loaded in quick compare'],
                ].map(([name, a, b, delta]) => (
                  <tr key={name} style={{ borderBottom: '1px solid #313244' }}>
                    <td style={{ padding: '6px 8px', color: '#a6adc8' }}>{name}</td>
                    <td style={{ padding: '6px 8px', color: '#cdd6f4', textAlign: 'right' }}>{a}</td>
                    <td style={{ padding: '6px 8px', color: '#cdd6f4', textAlign: 'right' }}>{b}</td>
                    <td style={{ padding: '6px 8px', color: '#f9e2af', textAlign: 'right' }}>{delta}</td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>

          <div style={{ display: 'grid', gridTemplateColumns: '1fr 1fr', gap: 16, marginBottom: 20 }}>
            <div style={{ background: '#181825', borderRadius: 8, padding: 18 }}>
              <h3 style={{ color: '#cba6f7', fontSize: 15, marginTop: 0 }}>Top Contributors</h3>
              {contributorData.map(row => (
                <div key={row.name} style={{ marginBottom: 10 }}>
                  <div style={{ display: 'flex', justifyContent: 'space-between', color: '#a6adc8', fontSize: 12, marginBottom: 4 }}>
                    <span>{row.name}</span>
                    <span>{((row.weight / totalContributorWeight) * 100).toFixed(1)}%</span>
                  </div>
                  <div style={{ height: 8, background: '#313244', borderRadius: 999, overflow: 'hidden' }}>
                    <div style={{ width: `${(row.weight / totalContributorWeight) * 100}%`, height: '100%', background: row.delta > 0 ? '#f38ba8' : '#a6e3a1' }} />
                  </div>
                </div>
              ))}
            </div>
            <div style={{ background: '#181825', borderRadius: 8, padding: 18 }}>
              <h3 style={{ color: '#cba6f7', fontSize: 15, marginTop: 0 }}>Distribution Overlay</h3>
              <ResponsiveContainer width="100%" height={180}>
                <BarChart data={pctRows} margin={{ top: 5, right: 18, left: 0, bottom: 5 }}>
                  <CartesianGrid strokeDasharray="3 3" stroke="#313244" />
                  <XAxis dataKey="pct" tick={{ fill: '#6c7086', fontSize: 10 }} />
                  <YAxis tick={{ fill: '#6c7086', fontSize: 10 }} tickFormatter={v => fmt(Number(v))} />
                  <Tooltip contentStyle={{ background: '#1e1e2e', border: '1px solid #45475a', borderRadius: 8 }} formatter={(v: number) => fmt(v)} />
                  <Bar dataKey="a" name={`Run ${runA}`} fill="#89b4fa" />
                  <Bar dataKey="b" name={`Run ${runB}`} fill="#cba6f7" />
                </BarChart>
              </ResponsiveContainer>
            </div>
          </div>
        </>
      )}
    </div>
  );
}

function Metric({ label, value, color = '#cdd6f4' }: { label: string; value: string; color?: string }) {
  return (
    <div>
      <div style={{ color: '#6c7086', fontSize: 12, marginBottom: 2 }}>{label}</div>
      <div style={{ color, fontSize: 16, fontWeight: 600 }}>{value}</div>
    </div>
  );
}
