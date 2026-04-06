import { useState } from 'react';
import ExperimentControl   from './components/ExperimentControl';
import LatencyDistribution from './components/LatencyDistribution';
import SpikeTimeline       from './components/SpikeTimeline';
import MicrostructureView  from './components/MicrostructureView';
import RunComparison       from './components/RunComparison';

type Screen = 'control' | 'latency' | 'spikes' | 'micro' | 'compare';

const NAV_ITEMS: { id: Screen; label: string; icon: string }[] = [
  { id: 'control', label: 'Control',       icon: '⚙' },
  { id: 'latency', label: 'Latency',       icon: '📊' },
  { id: 'spikes',  label: 'Spikes',        icon: '🔍' },
  { id: 'micro',   label: 'Microstructure',icon: '📈' },
  { id: 'compare', label: 'Compare',       icon: '⚖' },
];

export default function App() {
  const [screen, setScreen] = useState<Screen>('control');
  const [runId,  setRunId]  = useState(1);

  return (
    <div style={{
      minHeight: '100vh',
      background: '#1e1e2e',
      color: '#cdd6f4',
      fontFamily: "'JetBrains Mono', 'Fira Code', 'Cascadia Code', monospace",
    }}>
      {/* ── Header ── */}
      <div style={{
        background: '#181825', borderBottom: '1px solid #313244',
        padding: '0 24px', display: 'flex', alignItems: 'center', gap: 24, height: 56,
      }}>
        <div style={{ fontWeight: 700, fontSize: 16, color: '#89b4fa', letterSpacing: '0.03em' }}>
          ⚡ Latency Forensics Engine
        </div>

        {/* Run ID selector */}
        <div style={{ display: 'flex', alignItems: 'center', gap: 8, marginLeft: 'auto' }}>
          <span style={{ color: '#6c7086', fontSize: 12 }}>Run ID</span>
          <input
            type="number" value={runId} min={1}
            onChange={e => setRunId(parseInt(e.target.value) || 1)}
            style={{
              width: 70, background: '#1e1e2e', border: '1px solid #45475a',
              borderRadius: 6, color: '#cdd6f4', padding: '4px 8px',
              fontSize: 13, textAlign: 'center',
            }}
          />
        </div>
      </div>

      {/* ── Nav ── */}
      <div style={{
        background: '#181825', borderBottom: '1px solid #313244',
        padding: '0 24px', display: 'flex', gap: 4,
      }}>
        {NAV_ITEMS.map(({ id, label, icon }) => (
          <button
            key={id}
            onClick={() => setScreen(id)}
            style={{
              padding: '10px 16px',
              background: screen === id ? '#1e1e2e' : 'transparent',
              border: 'none',
              borderBottom: screen === id ? '2px solid #89b4fa' : '2px solid transparent',
              color: screen === id ? '#89b4fa' : '#6c7086',
              cursor: 'pointer',
              fontSize: 13,
              fontFamily: 'inherit',
              fontWeight: screen === id ? 700 : 400,
              transition: 'color 0.15s',
            }}
          >
            {icon} {label}
          </button>
        ))}
      </div>

      {/* ── Main content ── */}
      <div>
        {screen === 'control' && <ExperimentControl />}
        {screen === 'latency' && <LatencyDistribution runId={runId} />}
        {screen === 'spikes'  && <SpikeTimeline  runId={runId} />}
        {screen === 'micro'   && <MicrostructureView runId={runId} />}
        {screen === 'compare' && <RunComparison />}
      </div>
    </div>
  );
}
