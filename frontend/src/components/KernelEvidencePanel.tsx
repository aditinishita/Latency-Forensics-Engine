import { useEffect, useMemo, useState } from 'react';
import { Bar, BarChart, CartesianGrid, Line, LineChart, ResponsiveContainer, Tooltip, XAxis, YAxis } from 'recharts';
import {
  DegradationSnapshot,
  KernelCorrelation,
  KernelSnapshot,
  captureKernelSnapshot,
  getDegradationTimeline,
  getKernelCorrelation,
  getKernelSnapshot,
  getKernelTimeline,
} from '../api/client';

interface Props { runId: number }

function fmt(value?: number | null, digits = 1) {
  return typeof value === 'number' && Number.isFinite(value) ? value.toFixed(digits) : 'n/a';
}

function intFmt(value?: number | null) {
  return typeof value === 'number' && Number.isFinite(value) ? value.toLocaleString() : 'n/a';
}

function colorFor(classification: string) {
  if (classification === 'KERNEL_STABLE') return '#a6e3a1';
  if (classification === 'SCHEDULER_INTERFERENCE') return '#f9e2af';
  if (classification === 'NETWORK_SOFTIRQ_BURST') return '#94e2d5';
  if (classification === 'MEMORY_PRESSURE') return '#fab387';
  return '#f38ba8';
}

function pearson(xs: number[], ys: number[]) {
  const n = Math.min(xs.length, ys.length);
  if (n < 2) return null;
  const x = xs.slice(0, n);
  const y = ys.slice(0, n);
  const meanX = x.reduce((sum, v) => sum + v, 0) / n;
  const meanY = y.reduce((sum, v) => sum + v, 0) / n;
  let cov = 0;
  let varX = 0;
  let varY = 0;
  for (let i = 0; i < n; i += 1) {
    const dx = x[i] - meanX;
    const dy = y[i] - meanY;
    cov += dx * dy;
    varX += dx * dx;
    varY += dy * dy;
  }
  const denom = Math.sqrt(varX * varY);
  return denom > 0 ? cov / denom : null;
}

function MetricCard({ label, value, accent = '#cdd6f4' }: { label: string; value: string; accent?: string }) {
  return (
    <div style={{ background: '#181825', border: '1px solid #313244', borderRadius: 8, padding: 16 }}>
      <div style={{ color: '#6c7086', fontSize: 12, marginBottom: 6 }}>{label}</div>
      <div style={{ color: accent, fontSize: 22, fontWeight: 700 }}>{value}</div>
    </div>
  );
}

function hasPositiveSignal(rows: Array<Record<string, number | string | undefined>>, keys: string[]) {
  return rows.some(row => keys.some(key => {
    const value = row[key];
    return typeof value === 'number' && Number.isFinite(value) && value > 0;
  }));
}

export default function KernelEvidencePanel({ runId }: Props) {
  const [snapshot, setSnapshot] = useState<KernelSnapshot | null>(null);
  const [correlation, setCorrelation] = useState<KernelCorrelation | null>(null);
  const [timeline, setTimeline] = useState<KernelSnapshot[]>([]);
  const [degradationTimeline, setDegradationTimeline] = useState<DegradationSnapshot[]>([]);
  const [error, setError] = useState('');
  const [loading, setLoading] = useState(false);
  const [capturing, setCapturing] = useState(false);

  const refresh = async (capture = false) => {
    if (!runId) return;
    setLoading(true);
    setCapturing(capture);
    setError('');
    try {
      const [currentResult, corrResult, rowsResult, degradationResult] = await Promise.allSettled([
        capture ? captureKernelSnapshot(runId) : getKernelSnapshot(),
        getKernelCorrelation(runId),
        getKernelTimeline(runId, 20),
        getDegradationTimeline(runId, 20),
      ]);
      if (currentResult.status === 'fulfilled') setSnapshot(currentResult.value);
      if (corrResult.status === 'fulfilled') setCorrelation(corrResult.value);
      if (rowsResult.status === 'fulfilled') setTimeline(rowsResult.value);
      if (degradationResult.status === 'fulfilled') setDegradationTimeline(degradationResult.value);
      if (currentResult.status === 'rejected' && corrResult.status === 'rejected' && rowsResult.status === 'rejected') {
        setError('Kernel evidence unavailable. The API may be offline, or this host may not expose Linux /proc and /sys evidence to the container.');
      }
    } finally {
      setLoading(false);
      setCapturing(false);
    }
  };

  useEffect(() => {
    refresh(false);
  }, [runId]);

  const activeSnapshot = correlation?.snapshot || snapshot;
  const evidenceBadges = useMemo(() => {
    const e = activeSnapshot?.evidence || {};
    return [
      ['CPU PSI', !!e.pressure?.cpu?.some],
      ['Memory PSI', !!e.pressure?.memory?.some],
      ['IO PSI', !!e.pressure?.io?.some],
      ['SoftIRQ', !!e.softirqs && Object.keys(e.softirqs).length > 0],
      ['Interrupts', !!e.interrupts?.available],
      ['CPU freq', !!e.cpu_frequency?.available],
    ];
  }, [activeSnapshot]);
  const correlationRows = useMemo(() => {
    const n = Math.min(timeline.length, degradationTimeline.length);
    if (n < 2) return [];
    const kernelRows = timeline.slice(0, n);
    const latencySignal = degradationTimeline.slice(0, n).map(row => row.mahalanobis_d2 || row.health_score);
    return [
      {
        label: 'Scheduler delay <-> latency',
        value: pearson(kernelRows.map(row => (row.cpu_some_avg10 ?? 0) + (row.procs_blocked ?? 0)), latencySignal),
        evidence: `${n} aligned samples`,
      },
      {
        label: 'IRQ / SoftIRQ <-> latency',
        value: pearson(kernelRows.map(row => (row.softirq_delta ?? 0) + (row.net_rx_softirq_delta ?? 0)), latencySignal),
        evidence: `${n} aligned samples`,
      },
      {
        label: 'Page faults <-> latency',
        value: pearson(kernelRows.map(row => (row.page_fault_delta ?? 0) + (row.major_fault_delta ?? 0)), latencySignal),
        evidence: `${n} aligned samples`,
      },
    ];
  }, [timeline, degradationTimeline]);
  const pressureChartData = timeline.map((row, idx) => ({
    id: row.snapshot_id ?? idx + 1,
    cpu: row.cpu_some_avg10 ?? 0,
    io: row.io_some_avg10 ?? 0,
    blocked: row.procs_blocked ?? 0,
  }));
  const deltaChartData = timeline.map((row, idx) => ({
    id: row.snapshot_id ?? idx + 1,
    softirq: row.softirq_delta ?? 0,
    netrx: row.net_rx_softirq_delta ?? 0,
    faults: row.page_fault_delta ?? 0,
    major: row.major_fault_delta ?? 0,
  }));
  const hasPressureSignal = hasPositiveSignal(pressureChartData, ['cpu', 'io', 'blocked']);
  const hasDeltaSignal = hasPositiveSignal(deltaChartData, ['softirq', 'netrx', 'faults', 'major']);

  return (
    <div style={{ padding: 24 }}>
      <div style={{ display: 'flex', justifyContent: 'space-between', gap: 18, flexWrap: 'wrap', marginBottom: 20 }}>
        <div style={{ maxWidth: 820 }}>
          <h2 style={{ color: '#89b4fa', margin: '0 0 6px' }}>Kernel Evidence Correlation</h2>
          <p style={{ color: '#a6adc8', fontSize: 13, lineHeight: 1.6, margin: 0 }}>
            Correlates exchange-state degradation with Linux evidence from PSI, scheduler counters, softirqs, interrupts, page faults, CPU frequency, and NUMA counters.
          </p>
        </div>
        <button
          onClick={() => refresh(true)}
          disabled={loading}
          style={{
            background: loading ? '#45475a' : '#89b4fa',
            color: '#1e1e2e',
            border: 'none',
            borderRadius: 6,
            padding: '10px 14px',
            fontWeight: 700,
            cursor: loading ? 'default' : 'pointer',
            height: 40,
          }}
        >
          {capturing ? 'Capturing...' : loading ? 'Loading...' : 'Capture Snapshot'}
        </button>
      </div>

      {loading && !capturing && (
        <div style={{ color: '#6c7086', fontSize: 13, marginBottom: 16 }}>Loading stored kernel evidence...</div>
      )}

      {error && (
        <div style={{ background: '#181825', border: '1px solid #45475a', borderRadius: 8, padding: 18, marginBottom: 20 }}>
          <h3 style={{ color: '#f9e2af', fontSize: 15, margin: '0 0 8px' }}>Kernel Evidence Unavailable</h3>
          <div style={{ color: '#a6adc8', fontSize: 13, lineHeight: 1.6 }}>{error}</div>
        </div>
      )}

      {!error && correlation && (
        <div style={{ background: '#181825', border: '1px solid #313244', borderRadius: 8, padding: 18, marginBottom: 20 }}>
          <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(220px, 1fr))', gap: 16 }}>
            <div>
              <div style={{ color: '#6c7086', fontSize: 12 }}>Market Condition</div>
              <div style={{ color: '#cdd6f4', fontWeight: 700, marginTop: 4 }}>{correlation.market_condition}</div>
            </div>
            <div>
              <div style={{ color: '#6c7086', fontSize: 12 }}>Kernel Condition</div>
              <div style={{ color: colorFor(correlation.kernel_condition), fontWeight: 700, marginTop: 4 }}>{correlation.kernel_condition}</div>
            </div>
            <div>
              <div style={{ color: '#6c7086', fontSize: 12 }}>Confidence</div>
              <div style={{ color: '#f9e2af', fontWeight: 700, marginTop: 4 }}>{fmt(correlation.confidence_pct)}%</div>
            </div>
          </div>
          <div style={{ color: '#a6adc8', lineHeight: 1.6, marginTop: 16 }}>{correlation.attribution}</div>
          <div style={{ color: '#94e2d5', lineHeight: 1.6, marginTop: 10 }}>{correlation.mitigation}</div>
        </div>
      )}

      {!error && activeSnapshot && (
        <>
          <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(170px, 1fr))', gap: 14, marginBottom: 20 }}>
            <MetricCard label="Classification" value={activeSnapshot.classification} accent={colorFor(activeSnapshot.classification)} />
            <MetricCard label="Source Quality" value={activeSnapshot.source_quality} accent="#cba6f7" />
            <MetricCard label="CPU PSI avg10" value={`${fmt(activeSnapshot.cpu_some_avg10)}%`} accent="#f9e2af" />
            <MetricCard label="Memory full PSI" value={`${fmt(activeSnapshot.memory_full_avg10)}%`} accent="#fab387" />
            <MetricCard label="NET_RX SoftIRQ delta" value={intFmt(activeSnapshot.net_rx_softirq_delta)} accent="#94e2d5" />
            <MetricCard label="Major fault delta" value={intFmt(activeSnapshot.major_fault_delta)} accent="#f38ba8" />
            <MetricCard label="Running / Blocked" value={`${intFmt(activeSnapshot.procs_running)} / ${intFmt(activeSnapshot.procs_blocked)}`} accent="#a6e3a1" />
            <MetricCard label="CPU Frequency" value={activeSnapshot.cpu_freq_mhz ? `${fmt(activeSnapshot.cpu_freq_mhz, 0)} MHz` : activeSnapshot.cpu_governor || 'n/a'} accent="#89b4fa" />
          </div>

          <div style={{ background: '#181825', border: '1px solid #313244', borderRadius: 8, padding: 18, marginBottom: 20 }}>
            <h3 style={{ color: '#cba6f7', fontSize: 15, margin: '0 0 12px' }}>Evidence Sources</h3>
            <div style={{ display: 'flex', flexWrap: 'wrap', gap: 10 }}>
              {evidenceBadges.map(([label, available]) => (
                <span
                  key={label as string}
                  style={{
                    border: `1px solid ${available ? '#a6e3a1' : '#45475a'}`,
                    color: available ? '#a6e3a1' : '#6c7086',
                    borderRadius: 6,
                    padding: '6px 9px',
                    fontSize: 12,
                  }}
                >
                  {label}: {available ? 'available' : 'missing'}
                </span>
              ))}
            </div>
          </div>
        </>
      )}

      {!error && (
        <div style={{ background: '#181825', border: '1px solid #313244', borderRadius: 8, padding: 18, marginBottom: 20 }}>
          <h3 style={{ color: '#cba6f7', fontSize: 15, margin: '0 0 8px' }}>Numeric Correlation</h3>
          <div style={{ color: '#6c7086', fontSize: 12, marginBottom: 12 }}>
            Aligned against run #{runId} degradation distance. Values are Pearson r over stored snapshots; they are evidence, not proof of causality.
          </div>
          {correlationRows.length === 0 ? (
            <div style={{ color: '#a6adc8', fontSize: 13 }}>
              Need at least 2 kernel snapshots aligned with degradation rows. Run with kernel capture enabled or select a run with stored kernel snapshots.
            </div>
          ) : (
            <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(210px, 1fr))', gap: 12 }}>
              {correlationRows.map(row => (
                <div key={row.label} style={{ border: '1px solid #45475a', borderRadius: 8, padding: 12 }}>
                  <div style={{ color: '#a6adc8', fontSize: 12 }}>{row.label}</div>
                  <div style={{ color: row.value != null && Math.abs(row.value) > 0.65 ? '#f9e2af' : '#cdd6f4', fontSize: 24, fontWeight: 700, marginTop: 4 }}>
                    {row.value == null ? 'n/a' : row.value.toFixed(2)}
                  </div>
                  <div style={{ color: '#6c7086', fontSize: 11 }}>{row.evidence}</div>
                </div>
              ))}
            </div>
          )}
        </div>
      )}

      {!error && timeline.length > 0 && (
        <div style={{ display: 'grid', gridTemplateColumns: '1fr 1fr', gap: 16, marginBottom: 20 }}>
          <div style={{ background: '#181825', border: '1px solid #313244', borderRadius: 8, padding: 18 }}>
            <h3 style={{ color: '#cba6f7', fontSize: 15, margin: '0 0 12px' }}>PSI / Scheduler Pressure</h3>
            <div style={{ color: '#6c7086', fontSize: 12, marginBottom: 10 }}>
              Stored kernel snapshots. Single-snapshot runs render points because no line segment exists yet.
            </div>
            <ResponsiveContainer width="100%" height={190}>
              <LineChart data={pressureChartData} margin={{ top: 8, right: 18, left: 0, bottom: 4 }}>
                <CartesianGrid strokeDasharray="3 3" stroke="#313244" />
                <XAxis dataKey="id" tick={{ fill: '#6c7086', fontSize: 10 }} />
                <YAxis tick={{ fill: '#6c7086', fontSize: 10 }} domain={[0, 'dataMax']} allowDecimals />
                <Tooltip contentStyle={{ background: '#1e1e2e', border: '1px solid #45475a', borderRadius: 8 }} />
                <Line type="monotone" dataKey="cpu" name="CPU PSI avg10" stroke="#f9e2af" strokeWidth={2} dot={{ r: 4, fill: '#f9e2af' }} activeDot={{ r: 5 }} isAnimationActive={false} />
                <Line type="monotone" dataKey="io" name="IO PSI avg10" stroke="#89b4fa" strokeWidth={2} dot={{ r: 4, fill: '#89b4fa' }} activeDot={{ r: 5 }} isAnimationActive={false} />
                <Line type="monotone" dataKey="blocked" name="blocked procs" stroke="#f38ba8" strokeWidth={2} dot={{ r: 4, fill: '#f38ba8' }} activeDot={{ r: 5 }} isAnimationActive={false} />
              </LineChart>
            </ResponsiveContainer>
            {!hasPressureSignal && (
              <div style={{ color: '#6c7086', fontSize: 12, marginTop: 8 }}>
                Kernel pressure snapshots are present, but all plotted values are zero for this run.
              </div>
            )}
          </div>
          <div style={{ background: '#181825', border: '1px solid #313244', borderRadius: 8, padding: 18 }}>
            <h3 style={{ color: '#cba6f7', fontSize: 15, margin: '0 0 12px' }}>IRQ / Page Fault Deltas</h3>
            {hasDeltaSignal ? (
              <ResponsiveContainer width="100%" height={190}>
                <BarChart data={deltaChartData} margin={{ top: 8, right: 18, left: 0, bottom: 4 }}>
                  <CartesianGrid strokeDasharray="3 3" stroke="#313244" />
                  <XAxis dataKey="id" tick={{ fill: '#6c7086', fontSize: 10 }} />
                  <YAxis tick={{ fill: '#6c7086', fontSize: 10 }} allowDecimals={false} />
                  <Tooltip contentStyle={{ background: '#1e1e2e', border: '1px solid #45475a', borderRadius: 8 }} />
                  <Bar dataKey="softirq" name="SoftIRQ delta" fill="#94e2d5" minPointSize={3} isAnimationActive={false} />
                  <Bar dataKey="netrx" name="NET_RX delta" fill="#89b4fa" minPointSize={3} isAnimationActive={false} />
                  <Bar dataKey="faults" name="Page faults" fill="#fab387" minPointSize={3} isAnimationActive={false} />
                  <Bar dataKey="major" name="Major faults" fill="#f38ba8" minPointSize={3} isAnimationActive={false} />
                </BarChart>
              </ResponsiveContainer>
            ) : (
              <div style={{ minHeight: 190, display: 'flex', alignItems: 'center', justifyContent: 'center', border: '1px dashed #45475a', borderRadius: 8, color: '#6c7086', fontSize: 13, textAlign: 'center', padding: 18 }}>
                IRQ and page-fault counters were captured, but no deltas were observed for this run.
              </div>
            )}
          </div>
        </div>
      )}

      <div style={{ background: '#181825', border: '1px solid #313244', borderRadius: 8, padding: 18 }}>
        <h3 style={{ color: '#cba6f7', fontSize: 15, margin: '0 0 12px' }}>Stored Run Timeline</h3>
        {error ? (
          <div style={{ color: '#6c7086' }}>Kernel evidence unavailable for run #{runId}.</div>
        ) : timeline.length === 0 ? (
          <div style={{ color: '#6c7086' }}>
            No kernel evidence was collected for run #{runId}. Run with kernel capture enabled or select a run with stored kernel snapshots.
          </div>
        ) : (
          <div style={{ display: 'grid', gap: 8 }}>
            {timeline.map(row => (
              <div
                key={row.snapshot_id}
                style={{
                  display: 'flex',
                  flexWrap: 'wrap',
                  gap: 12,
                  color: '#a6adc8',
                  fontSize: 12,
                  alignItems: 'center',
                  borderBottom: '1px solid #313244',
                  padding: '8px 0',
                }}
              >
                <span style={{ minWidth: 44 }}>#{row.snapshot_id}</span>
                <span style={{ color: colorFor(row.classification), fontWeight: 700, minWidth: 120 }}>{row.classification}</span>
                <span>CPU {fmt(row.cpu_some_avg10)}%</span>
                <span>RX {intFmt(row.net_rx_softirq_delta)}</span>
                <span>pf {intFmt(row.major_fault_delta)}</span>
              </div>
            ))}
          </div>
        )}
      </div>
    </div>
  );
}
