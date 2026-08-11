import { useEffect, useState } from 'react';
import { listRuns, RunOut, startRun } from '../api/client';

const FIELD_STYLE: React.CSSProperties = {
  display: 'flex',
  alignItems: 'center',
  gap: 12,
  marginBottom: 10,
};

const LABEL_STYLE: React.CSSProperties = {
  width: 140,
  fontWeight: 600,
  color: '#cdd6f4',
  fontSize: 14,
};

const INPUT_STYLE: React.CSSProperties = {
  background: '#1e1e2e',
  border: '1px solid #45475a',
  borderRadius: 6,
  color: '#cdd6f4',
  padding: '6px 10px',
  fontSize: 14,
  width: 180,
};

export default function ExperimentControl({ onRunStarted }: { onRunStarted?: (runId?: number) => void }) {
  const [seed, setSeed] = useState(42);
  const [numOrders, setNumOrders] = useState(2000000);
  const [cancelRatio, setCancelRatio] = useState(0.20);
  const [priceStddev, setPriceStddev] = useState(50.0);
  const [configName, setConfigName] = useState('baseline');
  const [coreId, setCoreId] = useState(2);
  const [msg, setMsg] = useState('');
  const [runs, setRuns] = useState<RunOut[]>([]);
  const [loading, setLoading] = useState(false);

  const fetchRuns = () => {
    listRuns(20).then(setRuns).catch(() => {});
  };

  useEffect(() => {
    fetchRuns();
    const t = setInterval(fetchRuns, 3000);
    return () => clearInterval(t);
  }, []);

  const handleRun = async () => {
    setLoading(true);
    setMsg('Starting experiment...');
    try {
      const res = await startRun({
        seed,
        num_orders: numOrders,
        cancel_ratio: cancelRatio,
        price_stddev: priceStddev,
        config_name: configName,
        core_id: coreId,
        runs: 1,
        warmups: 1,
      });
      setMsg(`Experiment started as run ${res.run_id ? `#${res.run_id}` : '(pending id)'}; evidence panels stay pinned until the run completes.`);
      fetchRuns();
    } catch (e) {
      setMsg(`Error: ${e instanceof Error ? e.message : String(e)}`);
    } finally {
      setLoading(false);
    }
  };

  const statusColor = (s: string) =>
    s === 'complete' ? '#a6e3a1' : s === 'running' ? '#89b4fa' : '#f38ba8';

  return (
    <div style={{ padding: 28 }}>
      <h2 style={{ color: '#89b4fa', marginBottom: 20 }}>Experiment Control</h2>

      <div style={{ background: '#181825', borderRadius: 10, padding: 20, marginBottom: 24, maxWidth: 520 }}>
        <h3 style={{ color: '#cba6f7', marginBottom: 6, fontSize: 15 }}>Next Launch Configuration</h3>
        <div style={{ color: '#6c7086', fontSize: 12, lineHeight: 1.5, marginBottom: 16 }}>
          These values configure the next experiment launch. Recent Runs below summarizes completed persisted runs.
        </div>

        {[
          ['Seed', seed, setSeed, 'number'],
          ['Num Orders', numOrders, setNumOrders, 'number'],
          ['Cancel Ratio', cancelRatio, setCancelRatio, 'number'],
          ['Price Stddev', priceStddev, setPriceStddev, 'number'],
          ['Core ID', coreId, setCoreId, 'number'],
        ].map(([label, val, setter, type]) => (
          <div key={label as string} style={FIELD_STYLE}>
            <span style={LABEL_STYLE}>{label as string}</span>
            <input
              type={type as string}
              value={val as number}
              step={label === 'Cancel Ratio' || label === 'Price Stddev' ? 0.01 : 1}
              onChange={(e) => (setter as (v: number) => void)(parseFloat(e.target.value))}
              style={INPUT_STYLE}
            />
          </div>
        ))}

        <div style={FIELD_STYLE}>
          <span style={LABEL_STYLE}>Config Name</span>
          <input type="text" value={configName} onChange={(e) => setConfigName(e.target.value)} style={INPUT_STYLE} />
        </div>

        <button
          onClick={handleRun}
          disabled={loading}
          style={{
            marginTop: 8,
            padding: '10px 28px',
            borderRadius: 8,
            border: 'none',
            background: loading ? '#45475a' : '#89b4fa',
            color: '#1e1e2e',
            fontWeight: 700,
            fontSize: 15,
            cursor: loading ? 'not-allowed' : 'pointer',
          }}
        >
          {loading ? 'Starting...' : 'Run Experiment'}
        </button>

        {msg && <p style={{ marginTop: 12, color: msg.startsWith('Error') ? '#f38ba8' : '#a6e3a1', fontSize: 13 }}>{msg}</p>}
      </div>

      <div style={{ background: '#181825', borderRadius: 10, padding: 20, maxWidth: 760 }}>
        <h3 style={{ color: '#cba6f7', marginBottom: 14, fontSize: 15 }}>Recent Runs</h3>
        {runs.length === 0 ? (
          <p style={{ color: '#6c7086', fontSize: 13 }}>No runs yet. Start an experiment above.</p>
        ) : (
          <table style={{ width: '100%', borderCollapse: 'collapse', fontSize: 13 }}>
            <thead>
              <tr style={{ color: '#6c7086', textAlign: 'left' }}>
                {['ID', 'Config', 'Orders', 'Seed', 'TSC GHz', 'Env', 'Status'].map((h) => (
                  <th key={h} style={{ padding: '4px 8px', borderBottom: '1px solid #313244' }}>{h}</th>
                ))}
              </tr>
            </thead>
            <tbody>
              {runs.map((r) => (
                <tr key={r.run_id}>
                  <td style={{ padding: '5px 8px', color: '#89b4fa' }}>{r.run_id}</td>
                  <td style={{ padding: '5px 8px', color: '#cdd6f4' }}>{r.config_name}</td>
                  <td style={{ padding: '5px 8px', color: '#cdd6f4' }}>{r.num_orders.toLocaleString()}</td>
                  <td style={{ padding: '5px 8px', color: '#cdd6f4' }}>{r.seed}</td>
                  <td style={{ padding: '5px 8px', color: '#cdd6f4' }}>{r.tsc_ghz?.toFixed(3)}</td>
                  <td style={{ padding: '5px 8px', color: r.env_quality === 'CONTROLLED' ? '#a6e3a1' : '#fab387' }}>
                    {r.env_quality}{r.env_score ? ` (${r.env_score}/100)` : ''}
                    {r.env_explanation && (
                      <details style={{ color: '#6c7086', fontSize: 10, maxWidth: 240, marginTop: 3 }}>
                        <summary style={{ cursor: 'pointer', color: '#a6adc8' }}>Docker/WSL explanation</summary>
                        <div style={{ marginTop: 4, lineHeight: 1.4 }}>{r.env_explanation}</div>
                      </details>
                    )}
                  </td>
                  <td style={{ padding: '5px 8px', color: statusColor(r.status) }}>{r.status}</td>
                </tr>
              ))}
            </tbody>
          </table>
        )}
      </div>
    </div>
  );
}
