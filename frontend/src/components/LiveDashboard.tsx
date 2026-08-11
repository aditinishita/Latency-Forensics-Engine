import { useState, useEffect } from 'react';
import { LiveMetrics, metricsHistory, openConsoleStream, openMetricsStream } from '../api/client';

export default function LiveDashboard({ onLatestRun, selectedRunId }: { onLatestRun?: (runId?: number, status?: string) => void; selectedRunId: number }) {
  const [metrics, setMetrics] = useState<LiveMetrics | null>(null);
  const [history, setHistory] = useState<LiveMetrics[]>([]);
  const [consoleLines, setConsoleLines] = useState<string[]>(['waiting for engine log...']);

  useEffect(() => {
    metricsHistory(30)
      .then(rows => setHistory(rows.map((r: any) => ({
        run_id: r.run_id,
        p50_ns: r.p50_ns,
        p99_ns: r.p99_ns,
        p999_ns: r.p999_ns,
        max_ns: r.max_ns,
        throughput: r.throughput,
        regime: r.regime,
        status: r.status,
        ts: Date.now() / 1000,
      }))))
      .catch(() => {});
    const es = openMetricsStream((m) => {
      setMetrics(m);
      onLatestRun?.(m.run_id, m.status);
      setHistory(h => {
        const newHistory = [...h, m];
        if (newHistory.length > 60) newHistory.shift();
        return newHistory;
      });
    });
    return () => es.close();
  }, []);

  useEffect(() => {
    const es = openConsoleStream((line) => {
      setConsoleLines((lines) => {
        if (lines[lines.length - 1] === line) return lines;
        return [...lines.slice(-80), line];
      });
    });
    return () => es.close();
  }, []);

  if (!metrics) {
    return <div style={{ padding: 24, color: '#6c7086' }}>Connecting to metrics stream...</div>;
  }

  const fmtLatency = (ns?: number) => {
    if (!ns) return '-';
    if (ns >= 1_000_000) return `${(ns / 1_000_000).toFixed(2)} ms`;
    if (ns >= 1000) return `${(ns / 1000).toFixed(1)} us`;
    return `${ns} ns`;
  };

  const getP99Color = (p99: number) => {
    if (p99 < 5000) return '#a6e3a1';
    if (p99 < 10000) return '#fab387';
    return '#f38ba8';
  };

  const isNoisyTail = (metrics.p99_ns ?? 0) >= 50_000 || (metrics.p999_ns ?? 0) >= 100_000 || metrics.env_quality === 'DEGRADED';
  const title = metrics.status === 'running' ? 'Live Run Monitoring' : 'Last Completed Run';

  return (
    <div className="live-dashboard" style={{ padding: 24 }}>
      <div className="live-summary" style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', marginBottom: 20 }}>
        <h2 style={{ color: '#89b4fa', margin: 0 }}>{title}</h2>
        <div className="live-badges" style={{ display: 'flex', gap: 12 }}>
          <div className="live-badge" style={{ background: '#181825', padding: '4px 12px', borderRadius: 4, color: '#cdd6f4', fontSize: 12 }}>
            Run: <span style={{ color: '#89b4fa' }}>{metrics.run_id ? `#${metrics.run_id}` : '-'}</span>
          </div>
          <div className="live-badge" style={{ background: '#181825', padding: '4px 12px', borderRadius: 4, color: '#cdd6f4', fontSize: 12 }}>
            Evidence Run: <span style={{ color: metrics.run_id === selectedRunId ? '#a6e3a1' : '#f9e2af' }}>#{selectedRunId}</span>
          </div>
          <div className="live-badge" style={{ background: '#181825', padding: '4px 12px', borderRadius: 4, color: '#cdd6f4', fontSize: 12 }}>
            Status: <span style={{ color: metrics.status === 'running' ? '#a6e3a1' : '#6c7086' }}>{metrics.status}</span>
          </div>
          <div className="live-badge" style={{ background: '#181825', padding: '4px 12px', borderRadius: 4, color: '#cdd6f4', fontSize: 12 }}>
            Regime: <span style={{ color: '#cba6f7' }}>{metrics.regime}</span>
          </div>
        </div>
      </div>
      {(metrics.env_quality === 'DEGRADED' || isNoisyTail) && (
        <div style={{ background: '#fab38722', border: '1px solid #fab387', color: '#f9e2af', borderRadius: 8, padding: 12, marginBottom: 16, fontSize: 13 }}>
          Lab/noisy measurement: these tail numbers are from Docker/WSL or an uncontrolled host and should not be read as bare-metal HFT latency. Use an isolated Linux host, pinned cores, performance governor, turbo policy, disabled THP, and repeated runs for publishable claims.
        </div>
      )}
      {metrics.run_id && metrics.run_id !== selectedRunId && (
        <div style={{ background: '#181825', border: '1px solid #f9e2af', color: '#f9e2af', borderRadius: 8, padding: 12, marginBottom: 16, fontSize: 13 }}>
          Live metrics are from run #{metrics.run_id}; forensic tabs are pinned to completed evidence run #{selectedRunId}. Select a completed run explicitly before comparing panels.
        </div>
      )}

      <div className="metric-grid" style={{ display: 'grid', gridTemplateColumns: 'repeat(4, 1fr)', gap: 16, marginBottom: 24 }}>
        {[
          { label: 'Throughput', value: metrics.throughput ? `${(metrics.throughput / 1000).toFixed(1)}k op/s` : '-', color: '#89b4fa' },
          { label: 'p50 Latency', value: fmtLatency(metrics.p50_ns), color: '#cdd6f4' },
          { label: 'p99 Latency', value: fmtLatency(metrics.p99_ns), color: metrics.p99_ns ? getP99Color(metrics.p99_ns) : '#cdd6f4' },
          { label: 'p99.9 Latency', value: fmtLatency(metrics.p999_ns), color: '#f38ba8' },
        ].map(k => (
          <div className="metric-card" key={k.label} style={{ background: '#181825', padding: 20, borderRadius: 8, border: '1px solid #313244' }}>
            <div style={{ color: '#6c7086', fontSize: 13, marginBottom: 8 }}>{k.label}</div>
            <div className="metric-value" style={{ color: k.color, fontSize: 28, fontWeight: 700 }}>{k.value}</div>
          </div>
        ))}
      </div>

      <div className="history-grid" style={{ display: 'grid', gridTemplateColumns: '1fr 1fr', gap: 16, marginBottom: 16 }}>
          <div style={{ background: '#181825', padding: 20, borderRadius: 8, border: '1px solid #313244' }}>
            <h3 style={{ color: '#cba6f7', fontSize: 14, margin: '0 0 12px 0' }}>Throughput History</h3>
            <div style={{ display: 'flex', alignItems: 'flex-end', height: 100, gap: 2 }}>
              {history.map((h, i) => {
                  const max = Math.max(...history.map(x => x.throughput || 0));
                  const height = max > 0 && h.throughput ? (h.throughput / max) * 100 : 0;
                  return (
                      <div key={i} style={{ flex: 1, background: '#89b4fa', height: `${height}%`, minHeight: 1, opacity: 0.8 }} />
                  )
              })}
            </div>
          </div>
          <div style={{ background: '#181825', padding: 20, borderRadius: 8, border: '1px solid #313244' }}>
            <h3 style={{ color: '#cba6f7', fontSize: 14, margin: '0 0 12px 0' }}>p99 Latency History</h3>
            <div style={{ display: 'flex', alignItems: 'flex-end', height: 100, gap: 2 }}>
              {history.map((h, i) => {
                  const max = Math.max(...history.map(x => x.p99_ns || 0));
                  const height = max > 0 && h.p99_ns ? (h.p99_ns / max) * 100 : 0;
                  return (
                      <div key={i} style={{ flex: 1, background: h.p99_ns ? getP99Color(h.p99_ns) : '#313244', height: `${height}%`, minHeight: 1, opacity: 0.8 }} />
                  )
              })}
            </div>
          </div>
      </div>

      <div style={{ background: '#11111b', border: '1px solid #313244', borderRadius: 8, padding: 16 }}>
        <div style={{ display: 'flex', justifyContent: 'space-between', marginBottom: 10 }}>
          <h3 style={{ color: '#cba6f7', fontSize: 14, margin: 0 }}>Live Engine Console</h3>
          <span style={{ color: '#6c7086', fontSize: 12 }}>SSE log tail</span>
        </div>
        <pre
          style={{
            height: 220,
            overflow: 'auto',
            margin: 0,
            color: '#a6e3a1',
            fontSize: 12,
            lineHeight: 1.5,
            fontFamily: "'JetBrains Mono', 'Fira Code', 'Cascadia Code', monospace",
            whiteSpace: 'pre-wrap',
          }}
        >
          {consoleLines.join('\n')}
        </pre>
      </div>
    </div>
  );
}
