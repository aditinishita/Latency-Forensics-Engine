import { useEffect, useRef, useState } from 'react';
import ExperimentControl from './components/ExperimentControl';
import DegradationPanel from './components/DegradationPanel';
import LatencyDistribution from './components/LatencyDistribution';
import LiveDashboard from './components/LiveDashboard';
import KernelEvidencePanel from './components/KernelEvidencePanel';
import MicrostructureView from './components/MicrostructureView';
import RiskPanel from './components/RiskPanel';
import RunComparison from './components/RunComparison';
import SimulatorControl from './components/SimulatorControl';
import SpikeTimeline from './components/SpikeTimeline';
import { listRuns } from './api/client';

type Screen = 'live' | 'control' | 'simulator' | 'risk' | 'degradation' | 'kernel' | 'latency' | 'spikes' | 'micro' | 'compare';

const NAV_ITEMS: { id: Screen; label: string }[] = [
  { id: 'live', label: 'Live Dashboard' },
  { id: 'control', label: 'Control' },
  { id: 'simulator', label: 'Simulator' },
  { id: 'risk', label: 'Risk Layer' },
  { id: 'degradation', label: 'Degradation' },
  { id: 'kernel', label: 'Kernel Evidence' },
  { id: 'latency', label: 'Latency' },
  { id: 'spikes', label: 'Spikes' },
  { id: 'micro', label: 'Microstructure' },
  { id: 'compare', label: 'Compare' },
];

export default function App() {
  const [screen, setScreen] = useState<Screen>('live');
  const [runId, setRunId] = useState(1);
  const [runInput, setRunInput] = useState('1');
  const [liveRunId, setLiveRunId] = useState<number | undefined>();
  const manualRunSelection = useRef(false);

  useEffect(() => {
    listRuns(20)
      .then((runs) => {
        const latestComplete = runs.find((run) => run.status === 'complete');
        if (latestComplete && !manualRunSelection.current) {
          setRunId(latestComplete.run_id);
          setRunInput(String(latestComplete.run_id));
        }
      })
      .catch(() => {});
  }, []);

  const syncLiveRun = (latestRunId?: number, _status?: string) => {
    if (latestRunId) {
      setLiveRunId(latestRunId);
    }
  };

  const selectEvidenceRun = (latestRunId?: number) => {
    if (latestRunId) {
      manualRunSelection.current = false;
      setRunId(latestRunId);
      setRunInput(String(latestRunId));
    }
  };

  const commitRunInput = () => {
    const parsed = parseInt(runInput, 10);
    if (Number.isFinite(parsed) && parsed > 0) {
      manualRunSelection.current = true;
      setRunId(parsed);
      setRunInput(String(parsed));
    } else {
      setRunInput(String(runId));
    }
  };

  return (
    <div
      style={{
        minHeight: '100vh',
        background: '#1e1e2e',
        color: '#cdd6f4',
        fontFamily: "'JetBrains Mono', 'Fira Code', 'Cascadia Code', monospace",
      }}
    >
      <div
        className="app-header"
        style={{
          background: '#181825',
          borderBottom: '1px solid #313244',
          padding: '0 24px',
          display: 'flex',
          alignItems: 'center',
          gap: 24,
          height: 56,
        }}
      >
        <div className="app-title" style={{ fontWeight: 700, fontSize: 16, color: '#89b4fa', letterSpacing: '0.03em' }}>
          Latency Forensics Engine
        </div>

        <div className="run-selector" style={{ display: 'flex', alignItems: 'center', gap: 8, marginLeft: 'auto' }}>
          <span style={{ color: '#6c7086', fontSize: 12 }}>Selected Run ID</span>
          <input
            type="text"
            inputMode="numeric"
            value={runInput}
            onChange={(e) => {
              manualRunSelection.current = true;
              setRunInput(e.target.value);
            }}
            onBlur={commitRunInput}
            onKeyDown={(e) => {
              if (e.key === 'Enter') commitRunInput();
            }}
            style={{
              width: 76,
              background: '#1e1e2e',
              border: '1px solid #45475a',
              borderRadius: 6,
              color: '#cdd6f4',
              padding: '4px 8px',
              fontSize: 13,
              textAlign: 'center',
            }}
          />
          {liveRunId && liveRunId !== runId && (
            <span className="run-pin-status" style={{ color: '#f9e2af', fontSize: 12 }}>
              Live run #{liveRunId}; evidence pinned to #{runId}
            </span>
          )}
        </div>
      </div>

      <div
        className="app-nav"
        style={{
          background: '#181825',
          borderBottom: '1px solid #313244',
          padding: '0 24px',
          display: 'flex',
          gap: 4,
          flexWrap: 'wrap',
        }}
      >
        {NAV_ITEMS.map(({ id, label }) => (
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
            }}
          >
            {label}
          </button>
        ))}
      </div>

      <div>
        {screen === 'live' && <LiveDashboard onLatestRun={syncLiveRun} selectedRunId={runId} />}
        {screen === 'control' && <ExperimentControl onRunStarted={selectEvidenceRun} />}
        {screen === 'simulator' && <SimulatorControl onRunStarted={selectEvidenceRun} />}
        {screen === 'risk' && <RiskPanel />}
        {screen === 'degradation' && <DegradationPanel runId={runId} />}
        {screen === 'kernel' && <KernelEvidencePanel runId={runId} />}
        {screen === 'latency' && <LatencyDistribution runId={runId} />}
        {screen === 'spikes' && <SpikeTimeline runId={runId} />}
        {screen === 'micro' && <MicrostructureView runId={runId} />}
        {screen === 'compare' && <RunComparison currentRunId={runId} />}
      </div>
    </div>
  );
}
