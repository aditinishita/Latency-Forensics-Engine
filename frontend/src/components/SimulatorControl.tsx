import { useState } from 'react';
import { startRun } from '../api/client';

type ScenarioPreset = {
  label: string;
  desk: string;
  regime: string;
  mode: 'benchmark' | 'venue' | 'chaos';
  risk_enabled: boolean;
  num_orders: number;
  cancel_ratio: number;
  price_stddev: number;
  description: string;
  accent: string;
};

const PRESETS: ScenarioPreset[] = [
  {
    label: 'Open Auction Burst',
    desk: 'Auction Desk',
    regime: 'opening_burst',
    mode: 'venue',
    risk_enabled: true,
    num_orders: 250000,
    cancel_ratio: 0.08,
    price_stddev: 18.0,
    description: 'Clustered open, high volume, aggressive uncrossing pressure.',
    accent: '#89b4fa',
  },
  {
    label: 'Flash Crash',
    desk: 'Market Surveillance',
    regime: 'flash_crash',
    mode: 'chaos',
    risk_enabled: true,
    num_orders: 200000,
    cancel_ratio: 0.05,
    price_stddev: 80.0,
    description: 'Sell-side sweep pressure with abrupt depth collapse.',
    accent: '#f38ba8',
  },
  {
    label: 'Liquidity Vacuum',
    desk: 'Liquidity Risk',
    regime: 'liquidity_drought',
    mode: 'venue',
    risk_enabled: true,
    num_orders: 200000,
    cancel_ratio: 0.82,
    price_stddev: 65.0,
    description: 'Sparse resting depth with high cancel churn.',
    accent: '#fab387',
  },
  {
    label: 'Toxic Sweep',
    desk: 'Execution Quality',
    regime: 'toxic_sweep',
    mode: 'chaos',
    risk_enabled: true,
    num_orders: 200000,
    cancel_ratio: 0.02,
    price_stddev: 90.0,
    description: 'Aggressive 15-level sweep behavior under risk checks.',
    accent: '#f38ba8',
  },
  {
    label: 'Quote Stuffing',
    desk: 'Market Ops',
    regime: 'quote_stuffing',
    mode: 'venue',
    risk_enabled: false,
    num_orders: 150000,
    cancel_ratio: 0.7,
    price_stddev: 30.0,
    description: 'Burst quote and cancel traffic to stress cancel-map paths.',
    accent: '#cba6f7',
  },
  {
    label: 'Risk Breach Drill',
    desk: 'Risk Controls',
    regime: 'adversarial',
    mode: 'chaos',
    risk_enabled: true,
    num_orders: 120000,
    cancel_ratio: 0.35,
    price_stddev: 100.0,
    description: 'Maximum adversarial flow with the risk layer enabled.',
    accent: '#94e2d5',
  },
];

export default function SimulatorControl({ onRunStarted }: { onRunStarted?: (runId?: number) => void }) {
  const [loading, setLoading] = useState<string | null>(null);
  const [error, setError] = useState<string | null>(null);
  const [message, setMessage] = useState<string | null>(null);

  const launchPreset = async (preset: ScenarioPreset) => {
    setLoading(preset.label);
    setError(null);
    setMessage(null);

    try {
      const res = await startRun({
        seed: 42,
        num_orders: preset.num_orders,
        cancel_ratio: preset.cancel_ratio,
        price_stddev: preset.price_stddev,
        config_name: preset.label.toLowerCase().replace(/\s+/g, '_'),
        core_id: 2,
        regime: preset.regime,
        mode: preset.mode,
        risk_enabled: preset.risk_enabled,
        runs: 1,
        warmups: 0,
      });
      setMessage(`${preset.label} scenario running as run ${res.run_id ? `#${res.run_id}` : '(pending id)'}. Evidence panels stay pinned until the run completes.`);
    } catch (e) {
      setError(e instanceof Error ? e.message : 'Failed to launch scenario');
    } finally {
      setLoading(null);
    }
  };

  return (
    <div style={{ padding: 24 }}>
      <h2 style={{ color: '#89b4fa', marginBottom: 20 }}>Scenario Launcher</h2>
      <p style={{ color: '#6c7086', marginBottom: 24 }}>
        Desk-style stress presets for repeatable engine drills.
      </p>

      {error && (
        <div style={{ background: '#f38ba833', color: '#f38ba8', padding: 12, borderRadius: 8, marginBottom: 20 }}>
          {error}
        </div>
      )}
      {message && (
        <div style={{ background: '#a6e3a133', color: '#a6e3a1', padding: 12, borderRadius: 8, marginBottom: 20 }}>
          {message}
        </div>
      )}

      <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fill, minmax(280px, 1fr))', gap: 16 }}>
        {PRESETS.map((preset) => (
          <div
            key={preset.label}
            style={{
              background: '#181825',
              border: `1px solid ${preset.accent}`,
              borderRadius: 8,
              padding: 16,
            }}
          >
            <div style={{ color: '#6c7086', fontSize: 11, marginBottom: 6 }}>{preset.desk}</div>
            <h3 style={{ color: preset.accent, margin: '0 0 10px 0', fontSize: 16 }}>{preset.label}</h3>
            <p style={{ color: '#cdd6f4', fontSize: 13, lineHeight: 1.4, minHeight: 54, margin: '0 0 12px 0' }}>
              {preset.description}
            </p>
            <div style={{ color: '#6c7086', fontSize: 12, marginBottom: 14 }}>
              {preset.regime} / {preset.num_orders.toLocaleString()} orders / {preset.risk_enabled ? 'risk on' : 'risk off'}
            </div>
            <button
              onClick={() => launchPreset(preset)}
              disabled={loading !== null}
              style={{
                background: loading === preset.label ? '#45475a' : preset.accent,
                color: '#1e1e2e',
                border: 'none',
                borderRadius: 4,
                padding: '7px 12px',
                fontSize: 12,
                fontWeight: 700,
                cursor: loading ? 'not-allowed' : 'pointer',
              }}
            >
              {loading === preset.label ? 'Launching...' : 'Launch Scenario'}
            </button>
          </div>
        ))}
      </div>
    </div>
  );
}
