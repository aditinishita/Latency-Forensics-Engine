import { useEffect, useMemo, useState } from 'react';
import { Bar, BarChart, CartesianGrid, Line, LineChart, ResponsiveContainer, Tooltip, XAxis, YAxis } from 'recharts';
import {
  RiskConfig,
  RiskTelemetry,
  armKillSwitch,
  getRiskConfig,
  getRiskHistory,
  getRiskTelemetry,
  resetKillSwitch,
  setRiskConfig,
} from '../api/client';

const INPUT_STYLE: React.CSSProperties = {
  background: '#1e1e2e',
  border: '1px solid #45475a',
  borderRadius: 6,
  color: '#cdd6f4',
  padding: '6px 10px',
  fontSize: 14,
  width: 120,
};

const fmtState = (enabled: boolean, count: number) => {
  if (!enabled) return 'Disabled';
  return count === 0 ? 'Not Triggered' : count.toLocaleString();
};

export default function RiskPanel() {
  const [config, setConfig] = useState<RiskConfig | null>(null);
  const [telemetry, setTelemetry] = useState<RiskTelemetry | null>(null);
  const [history, setHistory] = useState<any[]>([]);

  const refresh = () => {
    getRiskTelemetry().then(setTelemetry).catch(() => {});
    getRiskHistory(30).then(setHistory).catch(() => {});
  };

  useEffect(() => {
    getRiskConfig().then(setConfig).catch(() => {});
    refresh();
    const t = setInterval(refresh, 1000);
    return () => clearInterval(t);
  }, []);

  if (!config) return <div style={{ padding: 24, color: '#6c7086' }}>Loading risk config...</div>;

  const handleSave = async () => {
    const newCfg = await setRiskConfig(config);
    setConfig(newCfg);
  };

  const total = telemetry?.orders_checked ?? 0;
  const rejects = telemetry?.total_rejects ?? 0;
  const rejectRate = total > 0 ? (rejects / total) * 100 : 0;
  const latestHistorical = history.length > 0 ? history[0] : null;
  const checksPerRun = latestHistorical ? Math.round(latestHistorical.num_orders ?? total) : total;
  const rejectsPerRun = latestHistorical ? Math.round(latestHistorical.risk_rejects ?? rejects) : rejects;
  const peakBurst = Math.max(0, ...history.map(r => r.risk_rejects ?? 0));
  const historyData = history.map(r => ({
    run: `#${r.run_id}`,
    rejects: r.risk_rejects ?? 0,
    rejectRate: r.num_orders ? ((r.risk_rejects ?? 0) / r.num_orders) * 100 : 0,
  }));

  const rejectBreakdown = [
    { name: 'Kill', count: telemetry?.kill_rejects ?? 0, state: fmtState(true, telemetry?.kill_rejects ?? 0) },
    { name: 'Fat Finger', count: telemetry?.fat_finger_rejects ?? 0, state: fmtState(config.enabled, telemetry?.fat_finger_rejects ?? 0) },
    { name: 'Notional', count: telemetry?.notional_rejects ?? 0, state: fmtState(config.enabled, telemetry?.notional_rejects ?? 0) },
    { name: 'STP', count: telemetry?.stp_rejects ?? 0, state: fmtState(config.stp_enabled, telemetry?.stp_rejects ?? 0) },
    { name: 'Collar', count: telemetry?.collar_rejects ?? 0, state: fmtState(config.enabled, telemetry?.collar_rejects ?? 0) },
  ];

  return (
    <div style={{ padding: 24 }}>
      <h2 style={{ color: '#89b4fa', marginBottom: 20 }}>Risk & Microstructure Controls</h2>

      <div style={{ display: 'grid', gridTemplateColumns: 'minmax(320px, 420px) 1fr', gap: 24 }}>
        <div style={{ background: '#181825', padding: 24, borderRadius: 8 }}>
          <h3 style={{ color: '#cba6f7', marginTop: 0, marginBottom: 20 }}>Configuration</h3>
          <div style={{ display: 'flex', flexDirection: 'column', gap: 16 }}>
            <label style={{ display: 'flex', alignItems: 'center', gap: 12 }}>
              <input type="checkbox" checked={config.enabled} onChange={e => setConfig({ ...config, enabled: e.target.checked })} />
              <span style={{ color: '#cdd6f4', fontWeight: 600 }}>Enable Risk Layer</span>
            </label>
            <label style={{ display: 'flex', alignItems: 'center', gap: 12 }}>
              <input type="checkbox" checked={config.stp_enabled} onChange={e => setConfig({ ...config, stp_enabled: e.target.checked })} />
              <span style={{ color: '#cdd6f4' }}>Self-Trade Prevention</span>
            </label>
            {[
              ['Max Order Size', 'max_order_size'],
              ['Fat Finger Pct', 'fat_finger_pct'],
              ['Max Notional', 'max_notional'],
              ['Price Collar Ticks', 'collar_ticks'],
            ].map(([label, key]) => (
              <div key={label} style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center' }}>
                <span style={{ color: '#a6adc8' }}>{label}</span>
                <input
                  type="number"
                  value={(config as any)[key]}
                  onChange={e => setConfig({ ...config, [key]: Number(e.target.value) })}
                  style={INPUT_STYLE}
                />
              </div>
            ))}
            <button onClick={handleSave} style={{ background: '#89b4fa', color: '#1e1e2e', border: 'none', padding: '8px 16px', borderRadius: 4, fontWeight: 600, marginTop: 8, cursor: 'pointer' }}>
              Save Configuration
            </button>
          </div>
        </div>

        <div style={{ display: 'grid', gap: 16 }}>
          <div style={{ background: '#181825', padding: 20, borderRadius: 8, border: `2px solid ${telemetry?.kill_switch_armed ? '#f38ba8' : '#313244'}` }}>
            <h3 style={{ color: telemetry?.kill_switch_armed ? '#f38ba8' : '#cba6f7', marginTop: 0, marginBottom: 12 }}>
              Kill Switch: {telemetry?.kill_switch_armed ? 'ARMED' : 'DISARMED'}
            </h3>
            <div style={{ display: 'flex', gap: 12 }}>
              <button onClick={armKillSwitch} style={{ background: '#f38ba8', color: '#1e1e2e', border: 'none', padding: '10px 18px', borderRadius: 6, fontWeight: 700, cursor: 'pointer' }}>ARM</button>
              <button onClick={resetKillSwitch} style={{ background: '#1e1e2e', color: '#a6e3a1', border: '1px solid #a6e3a1', padding: '10px 18px', borderRadius: 6, fontWeight: 700, cursor: 'pointer' }}>RESET</button>
            </div>
          </div>

          <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(150px, 1fr))', gap: 12 }}>
            {[
              ['Checks', total.toLocaleString(), '#89b4fa'],
              ['Rejects', rejects.toLocaleString(), '#f38ba8'],
              ['Reject Rate', `${rejectRate.toFixed(3)}%`, '#f9e2af'],
              ['Peak Burst', peakBurst.toLocaleString(), '#fab387'],
              ['Latest completed checks', checksPerRun.toLocaleString(), '#94e2d5'],
              ['Latest completed rejects', rejectsPerRun.toLocaleString(), '#cba6f7'],
            ].map(([label, value, color]) => (
              <div key={label} style={{ background: '#181825', border: '1px solid #313244', borderRadius: 8, padding: 14 }}>
                <div style={{ color: '#6c7086', fontSize: 12 }}>{label}</div>
                <div style={{ color, fontSize: 22, fontWeight: 700 }}>{value}</div>
              </div>
            ))}
          </div>
          <div style={{ color: '#6c7086', fontSize: 12, lineHeight: 1.5 }}>
            Live counters show the currently configured risk layer. Latest completed values come from the newest persisted run and can differ from the active telemetry counters.
          </div>

          <div style={{ display: 'grid', gridTemplateColumns: '1fr 1fr', gap: 16 }}>
            <div style={{ background: '#181825', borderRadius: 8, padding: 18 }}>
              <h3 style={{ color: '#cba6f7', fontSize: 15, marginTop: 0 }}>Reject Timeline</h3>
              <div style={{ color: '#6c7086', fontSize: 12, marginBottom: 8 }}>Per completed run, not per second.</div>
              <ResponsiveContainer width="100%" height={180}>
                <LineChart data={historyData}>
                  <CartesianGrid strokeDasharray="3 3" stroke="#313244" />
                  <XAxis dataKey="run" tick={{ fill: '#6c7086', fontSize: 10 }} />
                  <YAxis tick={{ fill: '#6c7086', fontSize: 10 }} />
                  <Tooltip contentStyle={{ background: '#1e1e2e', border: '1px solid #45475a', borderRadius: 8 }} />
                  <Line type="monotone" dataKey="rejects" stroke="#f38ba8" dot strokeWidth={2} />
                </LineChart>
              </ResponsiveContainer>
            </div>
            <div style={{ background: '#181825', borderRadius: 8, padding: 18 }}>
              <h3 style={{ color: '#cba6f7', fontSize: 15, marginTop: 0 }}>Reject Class Breakdown</h3>
              <ResponsiveContainer width="100%" height={150}>
                <BarChart data={rejectBreakdown}>
                  <CartesianGrid strokeDasharray="3 3" stroke="#313244" />
                  <XAxis dataKey="name" tick={{ fill: '#6c7086', fontSize: 10 }} />
                  <YAxis tick={{ fill: '#6c7086', fontSize: 10 }} />
                  <Tooltip
                    contentStyle={{ background: '#1e1e2e', border: '1px solid #45475a', borderRadius: 8 }}
                    formatter={(v: number, _name, item: any) => [v === 0 ? item.payload.state : v.toLocaleString(), 'rejects']}
                  />
                  <Bar dataKey="count" fill="#f38ba8" />
                </BarChart>
              </ResponsiveContainer>
              <div style={{ display: 'grid', gap: 4, marginTop: 8 }}>
                {rejectBreakdown.map(row => (
                  <div key={row.name} style={{ display: 'flex', justifyContent: 'space-between', color: '#a6adc8', fontSize: 12 }}>
                    <span>{row.name}</span>
                    <span style={{ color: row.count > 0 ? '#f38ba8' : '#6c7086' }}>{row.count > 0 ? row.count.toLocaleString() : row.state}</span>
                  </div>
                ))}
              </div>
            </div>
          </div>
        </div>
      </div>
    </div>
  );
}
