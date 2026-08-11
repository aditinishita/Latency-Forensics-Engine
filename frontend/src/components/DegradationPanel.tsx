import { useEffect, useMemo, useState } from 'react';
import {
  Bar, BarChart, CartesianGrid, Cell, Line, LineChart, ResponsiveContainer,
  Tooltip, XAxis, YAxis,
} from 'recharts';
import {
  DegradationEvent,
  DegradationEvaluation,
  DegradationPostmortem,
  DegradationSnapshot,
  LatestDegradationScore,
  getDegradationEvents,
  getDegradationEvaluation,
  getDegradationPostmortem,
  getDegradationScore,
  getDegradationTimeline,
} from '../api/client';

interface Props { runId: number }

const featureLabels = [
  'Ack latency',
  'Fill variance',
  'Cancel skew',
  'Sweep depth',
  'Queue entropy',
  'Heartbeat wobble',
  'Queue pressure',
  'System lag',
];

const palette = ['#89b4fa', '#a6e3a1', '#fab387', '#f38ba8', '#cba6f7', '#94e2d5', '#f9e2af', '#eba0ac'];

function severityColor(severity: string) {
  if (severity === 'NO_DATA') return '#6c7086';
  if (severity === 'OK') return '#a6e3a1';
  if (severity === 'WARNING') return '#f9e2af';
  if (severity === 'CRITICAL') return '#fab387';
  return '#f38ba8';
}

function fmt(value: number, digits = 1) {
  return Number.isFinite(value) ? value.toFixed(digits) : '0.0';
}

function Badge({ label, color = '#a6adc8' }: { label: string; color?: string }) {
  return (
    <span style={{ border: `1px solid ${color}`, color, borderRadius: 6, padding: '5px 8px', fontSize: 12 }}>
      {label}
    </span>
  );
}

export default function DegradationPanel({ runId }: Props) {
  const [score, setScore] = useState<LatestDegradationScore | null>(null);
  const [timeline, setTimeline] = useState<DegradationSnapshot[]>([]);
  const [events, setEvents] = useState<DegradationEvent[]>([]);
  const [evaluation, setEvaluation] = useState<DegradationEvaluation | null>(null);
  const [postmortem, setPostmortem] = useState<DegradationPostmortem | null>(null);
  const [error, setError] = useState('');

  useEffect(() => {
    if (!runId) return;
    setError('');
    Promise.all([
      getDegradationScore(runId),
      getDegradationTimeline(runId, 500),
      getDegradationEvents(runId),
      getDegradationPostmortem(runId),
      getDegradationEvaluation(runId),
    ])
      .then(([scoreData, timelineData, eventData, postmortemData, evaluationData]) => {
        setScore(scoreData);
        setTimeline(timelineData);
        setEvents(eventData);
        setPostmortem(postmortemData);
        setEvaluation(evaluationData);
      })
      .catch(e => setError(e.message));
  }, [runId]);

  const chartData = useMemo(() => timeline.map(s => ({
    order: s.order_index,
    health: Number(fmt(s.health_score, 2)),
    d2: Number(fmt(s.mahalanobis_d2, 2)),
    horizon: Number(fmt(s.horizon_seconds, 2)),
    regime: s.regime_label,
  })), [timeline]);

  const attributionData = useMemo(() => {
    const source = timeline[timeline.length - 1]?.attribution ?? [];
    return featureLabels.map((name, i) => ({
      name,
      pct: Number(fmt((source[i] ?? 0) * 100, 2)),
    }));
  }, [timeline]);

  if (error) return <div style={{ padding: 24, color: '#f38ba8' }}>Error: {error}</div>;
  if (!score) return <div style={{ padding: 24, color: '#6c7086' }}>Select a run ID to view degradation telemetry.</div>;

  const color = severityColor(score.severity);
  const noEvidence =
    score.severity === 'NO_DATA' ||
    timeline.length === 0 &&
    events.length === 0 &&
    (score.mahalanobis_d2 ?? 0) === 0 &&
    ['HEALTHY', 'NO_EVIDENCE'].includes(score.regime_label);
  const fillProbabilityLoss = Math.max(
    0,
    evaluation?.queue_position_impact.expected_fill_probability_loss_pct ?? 0,
  );
  const displayHealth = noEvidence ? 'N/A' : `${fmt(score.health_score)}%`;
  const displayD2 = noEvidence ? '-' : fmt(score.mahalanobis_d2, 2);
  const displayRegime = noEvidence ? 'Unknown' : score.regime_label;
  const displayHorizon = noEvidence ? 'Unavailable' : `${fmt(score.horizon_seconds)}s`;
  const displaySeverity = noEvidence ? 'Unavailable' : score.severity;
  const isDerivedEvidence =
    score.regime_label.startsWith('DERIVED_') ||
    timeline.some(row => row.regime_label.startsWith('DERIVED_')) ||
    events.some(ev => ev.old_regime_label.startsWith('DERIVED_') || ev.new_regime_label.startsWith('DERIVED_'));
  const evidenceCount = timeline.length + events.length;
  const inferenceMethod = isDerivedEvidence
    ? 'Derived from spike telemetry: latency, queue wait, match time, spike class, and book context.'
    : 'Measured from native degradation snapshots emitted by the engine.';
  const methodShort = isDerivedEvidence ? 'spike-derived heuristic' : 'native predictor';
  const rootCauseConfidence = Math.max(0, Math.min(99, evaluation?.confidence_pct ?? 0));
  const interventionConfidence = Math.max(0, Math.min(95, (evaluation?.confidence_pct ?? 0) * 0.85));
  const leadPending = !!evaluation?.warning_order_index && !evaluation?.breach_order_index && !evaluation?.detected_before_breach;
  const rootCauseTotal = evaluation?.top_root_causes.reduce((sum, cause) => sum + cause.attribution_pct, 0) ?? 0;
  const residualAttribution = Math.max(0, 100 - rootCauseTotal);
  const validationEvents = [
    evaluation?.warning_order_index,
    evaluation?.breach_order_index,
  ].filter(value => value != null).length;
  const transitionGroups: Array<{ first: DegradationEvent; last: DegradationEvent; count: number }> = [];
  for (const ev of events) {
    const prev = transitionGroups[transitionGroups.length - 1];
    const isNearbyOscillation =
      prev &&
      ev.order_index - prev.last.order_index <= 1000 &&
      ev.old_regime_label.replace('DERIVED_', '') === prev.last.new_regime_label.replace('DERIVED_', '');
    if (isNearbyOscillation) {
      prev.last = ev;
      prev.count += 1;
    } else {
      transitionGroups.push({ first: ev, last: ev, count: 1 });
    }
  }

  return (
    <div style={{ padding: 24 }}>
      <div style={{ display: 'flex', justifyContent: 'space-between', gap: 20, flexWrap: 'wrap', marginBottom: 20 }}>
        <div style={{ maxWidth: 820 }}>
          <h2 style={{ color: '#89b4fa', margin: '0 0 6px' }}>Predictive Market Infrastructure Degradation Engine</h2>
          <p style={{ color: '#a6adc8', fontSize: 13, lineHeight: 1.6, margin: 0 }}>
            Tracks the joint distribution of market microstructure and infrastructure micro-signals before individual metrics exceed absolute thresholds.
          </p>
          <div style={{ display: 'flex', gap: 10, flexWrap: 'wrap', marginTop: 12 }}>
            <Badge label={`Evidence run #${runId}`} color="#89b4fa" />
            <Badge label={isDerivedEvidence ? 'Derived from spike telemetry' : 'Native measured evidence'} color={isDerivedEvidence ? '#f9e2af' : '#a6e3a1'} />
            <Badge label={`${evidenceCount.toLocaleString()} evidence rows`} />
            <Badge label={`Method: ${methodShort}`} color="#94e2d5" />
          </div>
        </div>
        <div style={{ border: '1px solid #f9e2af', color: '#f9e2af', padding: '10px 12px', borderRadius: 6, fontSize: 12, alignSelf: 'flex-start' }}>
          Audit View
        </div>
      </div>

      <div style={{ background: '#181825', border: '1px solid #313244', borderRadius: 8, padding: 18, marginBottom: 20 }}>
        <div style={{ color: '#cdd6f4', fontSize: 13, lineHeight: 1.7 }}>
          Real-time multivariate statistical subsystem for the high-performance C++ matching engine simulator. Telemetry is buffered in memory during the run to preserve matching-thread cache affinity.
        </div>
        <div style={{ display: 'flex', gap: 10, flexWrap: 'wrap', marginTop: 14, color: '#a6adc8', fontSize: 12 }}>
          {['order ack latency', 'fill variance', 'cancel skew', 'spread instability', 'queue entropy', 'heartbeat wobble', 'page faults', 'CPU migration', 'socket backlog'].map(item => (
            <span key={item} style={{ border: '1px solid #45475a', borderRadius: 6, padding: '5px 8px' }}>{item}</span>
          ))}
        </div>
      </div>

      <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(260px, 1fr))', gap: 14, marginBottom: 20 }}>
        <div style={{ background: '#181825', border: '1px solid #313244', borderRadius: 8, padding: 16 }}>
          <div style={{ color: '#a6e3a1', fontSize: 12, fontWeight: 700, marginBottom: 6 }}>Measured Evidence</div>
          <div style={{ color: '#a6adc8', fontSize: 12, lineHeight: 1.6 }}>
            Native degradation snapshots and transition events are shown as measured evidence when present for run #{runId}.
          </div>
        </div>
        <div style={{ background: '#181825', border: '1px solid #313244', borderRadius: 8, padding: 16 }}>
          <div style={{ color: '#f9e2af', fontSize: 12, fontWeight: 700, marginBottom: 6 }}>Derived Inference</div>
          <div style={{ color: '#a6adc8', fontSize: 12, lineHeight: 1.6 }}>
            Derived rows are reconstructed from spike telemetry and are visually labeled separately from native measurements.
          </div>
        </div>
      </div>

      {noEvidence && (
        <div style={{ background: '#181825', border: '1px solid #45475a', borderRadius: 8, padding: 18, marginBottom: 20 }}>
          <h3 style={{ color: '#f9e2af', fontSize: 15, margin: '0 0 8px' }}>No Degradation Evidence Recorded</h3>
          <div style={{ color: '#a6adc8', fontSize: 13, lineHeight: 1.6 }}>
            Run #{runId} has no degradation snapshots or regime-transition events in storage. The engine is not claiming perfect health here; it has no predictive evidence for this run. Use a simulator preset that emits degradation telemetry, or rerun after rebuilding the native runner with degradation capture enabled.
          </div>
        </div>
      )}

      <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(190px, 1fr))', gap: 14, marginBottom: 20 }}>
        <div style={{ background: '#181825', borderRadius: 8, padding: 16 }}>
          <div style={{ color: '#6c7086', fontSize: 12 }}>Health</div>
          <div style={{ color, fontSize: 30, fontWeight: 700 }}>{displayHealth}</div>
        </div>
        <div style={{ background: '#181825', borderRadius: 8, padding: 16 }}>
          <div style={{ color: '#6c7086', fontSize: 12 }}>Mahalanobis D2</div>
          <div style={{ color: '#cdd6f4', fontSize: 30, fontWeight: 700 }}>{displayD2}</div>
        </div>
        <div style={{ background: '#181825', borderRadius: 8, padding: 16 }}>
          <div style={{ color: '#6c7086', fontSize: 12 }}>Regime</div>
          <div style={{ color: '#cba6f7', fontSize: 22, fontWeight: 700 }}>{displayRegime}</div>
        </div>
        <div style={{ background: '#181825', borderRadius: 8, padding: 16 }}>
          <div style={{ color: '#6c7086', fontSize: 12 }}>Horizon</div>
          <div style={{ color: '#94e2d5', fontSize: 30, fontWeight: 700 }}>{displayHorizon}</div>
        </div>
      </div>

      {evaluation && !noEvidence && (
        <div style={{ background: '#181825', border: '1px solid #313244', borderRadius: 8, padding: 18, marginBottom: 20 }}>
          <div style={{ display: 'flex', justifyContent: 'space-between', gap: 16, flexWrap: 'wrap', marginBottom: 16 }}>
            <div>
              <h3 style={{ color: '#cba6f7', fontSize: 15, margin: '0 0 6px' }}>Prediction Evidence</h3>
              <div style={{ color: '#a6adc8', fontSize: 12 }}>
                {evaluation.detected_before_breach
                  ? 'Warning emitted before the first modeled latency breach.'
                  : evaluation.false_alarm
                    ? 'Warning emitted, but no breach was observed in this run.'
                    : 'No early breach warning observed for this run.'}
              </div>
              <div style={{ color: '#6c7086', fontSize: 12, marginTop: 6 }}>{inferenceMethod}</div>
              <div style={{ color: '#6c7086', fontSize: 12, marginTop: 4 }}>
                Prediction, root-cause, and intervention confidence share the same evidence score; intervention confidence is discounted by 15% for mitigation uncertainty.
              </div>
            </div>
            <div style={{ color: evaluation.detected_before_breach ? '#a6e3a1' : '#f9e2af', fontSize: 24, fontWeight: 700 }}>
              {evaluation.prediction_state}
            </div>
          </div>

          <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(160px, 1fr))', gap: 12, marginBottom: 16 }}>
            <div>
              <div style={{ color: '#6c7086', fontSize: 12 }}>Confidence</div>
              <div style={{ color: '#89b4fa', fontSize: 24, fontWeight: 700 }}>{fmt(evaluation.confidence_pct)}%</div>
            </div>
            <div>
              <div style={{ color: '#6c7086', fontSize: 12 }}>Lead Orders</div>
              <div style={{ color: leadPending ? '#f9e2af' : '#a6e3a1', fontSize: 24, fontWeight: 700 }}>
                {leadPending ? 'Pending' : evaluation.lead_orders.toLocaleString()}
              </div>
            </div>
            <div>
              <div style={{ color: '#6c7086', fontSize: 12 }}>Lead Time</div>
              <div style={{ color: leadPending ? '#f9e2af' : '#94e2d5', fontSize: 24, fontWeight: 700 }}>
                {leadPending ? 'Pending breach' : `${fmt(evaluation.lead_time_seconds, 4)}s`}
              </div>
            </div>
            <div>
              <div style={{ color: '#6c7086', fontSize: 12 }}>Precision / Recall Proxy (%)</div>
              <div style={{ color: '#f9e2af', fontSize: 24, fontWeight: 700 }}>
                {fmt(evaluation.precision_proxy * 100, 0)}% / {fmt(evaluation.recall_proxy * 100, 0)}%
              </div>
              <div style={{ color: '#6c7086', fontSize: 11, marginTop: 3 }}>
                Proxy validation window: {validationEvents || 1} event{(validationEvents || 1) === 1 ? '' : 's'}; not a repeated-run accuracy claim.
              </div>
            </div>
            <div>
              <div style={{ color: '#6c7086', fontSize: 12 }}>Class</div>
              <div style={{ color: '#fab387', fontSize: 20, fontWeight: 700 }}>{evaluation.degradation_class}</div>
            </div>
            <div>
              <div style={{ color: '#6c7086', fontSize: 12 }}>P(breach 10s)</div>
              <div style={{ color: '#f38ba8', fontSize: 24, fontWeight: 700 }}>{fmt(evaluation.survival.breach_probability_10s)}%</div>
            </div>
          </div>

          <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(260px, 1fr))', gap: 16 }}>
            <div>
              <div style={{ color: '#6c7086', fontSize: 12, marginBottom: 8 }}>Root Causes</div>
              {evaluation.top_root_causes.map(cause => (
                <div key={cause.feature} style={{ borderBottom: '1px solid #313244', padding: '7px 0', fontSize: 13 }}>
                  <div style={{ display: 'flex', justifyContent: 'space-between', gap: 10 }}>
                    <span style={{ color: '#cdd6f4' }}>{cause.feature}</span>
                    <span style={{ color: '#fab387' }}>{fmt(cause.attribution_pct)}%</span>
                  </div>
                  <div style={{ color: '#6c7086', fontSize: 11, marginTop: 3 }}>
                    model confidence {fmt(rootCauseConfidence, 0)}% applies to the overall inference / evidence rows {evidenceCount.toLocaleString()} / {methodShort}
                  </div>
                </div>
              ))}
              {residualAttribution > 0.05 && (
                <div style={{ borderBottom: '1px solid #313244', padding: '7px 0', fontSize: 13 }}>
                  <div style={{ display: 'flex', justifyContent: 'space-between', gap: 10 }}>
                    <span style={{ color: '#6c7086' }}>other / residual</span>
                    <span style={{ color: '#6c7086' }}>{fmt(residualAttribution)}%</span>
                  </div>
                </div>
              )}
            </div>
            <div>
              <div style={{ color: '#6c7086', fontSize: 12, marginBottom: 8 }}>Estimated Economic Impact</div>
              <div style={{ display: 'flex', justifyContent: 'space-between', borderBottom: '1px solid #313244', padding: '7px 0', fontSize: 13 }}>
                <span style={{ color: '#cdd6f4' }}>Missed fills</span>
                <span style={{ color: '#f38ba8' }}>{evaluation.economic_impact.estimated_missed_fills.toLocaleString()}</span>
              </div>
              <div style={{ display: 'flex', justifyContent: 'space-between', borderBottom: '1px solid #313244', padding: '7px 0', fontSize: 13 }}>
                <span style={{ color: '#cdd6f4' }}>Spread loss</span>
                <span style={{ color: '#f38ba8' }}>${evaluation.economic_impact.estimated_spread_loss_usd.toLocaleString()}</span>
              </div>
              <div style={{ display: 'flex', justifyContent: 'space-between', padding: '7px 0', fontSize: 13 }}>
                <span style={{ color: '#cdd6f4' }}>Opportunity cost</span>
                <span style={{ color: '#f38ba8' }}>${evaluation.economic_impact.estimated_opportunity_cost_usd.toLocaleString()}</span>
              </div>
            </div>
            <div>
              <div style={{ color: '#6c7086', fontSize: 12, marginBottom: 8 }}>Queue Position Impact</div>
              <div style={{ display: 'flex', justifyContent: 'space-between', borderBottom: '1px solid #313244', padding: '7px 0', fontSize: 13 }}>
                <span style={{ color: '#cdd6f4' }}>Position loss</span>
                <span style={{ color: '#f38ba8' }}>{evaluation.queue_position_impact.expected_queue_position_loss.toLocaleString()} places</span>
              </div>
              <div style={{ display: 'flex', justifyContent: 'space-between', borderBottom: '1px solid #313244', padding: '7px 0', fontSize: 13 }}>
                <span style={{ color: '#cdd6f4' }}>Fill probability loss</span>
                <span style={{ color: fillProbabilityLoss > 0 ? '#f38ba8' : '#6c7086' }}>
                  {fmt(fillProbabilityLoss)}% loss
                </span>
              </div>
              <div style={{ display: 'flex', justifyContent: 'space-between', borderBottom: '1px solid #313244', padding: '7px 0', fontSize: 13 }}>
                <span style={{ color: '#cdd6f4' }}>Adverse selection</span>
                <span style={{ color: '#f38ba8' }}>${evaluation.queue_position_impact.expected_adverse_selection_cost_usd.toLocaleString()}</span>
              </div>
              <div style={{ display: 'flex', justifyContent: 'space-between', padding: '7px 0', fontSize: 13 }}>
                <span style={{ color: '#cdd6f4' }}>Spread capture loss</span>
                <span style={{ color: '#f38ba8' }}>${evaluation.queue_position_impact.expected_spread_capture_loss_usd.toLocaleString()}</span>
              </div>
            </div>
            <div>
              <div style={{ color: '#6c7086', fontSize: 12, marginBottom: 8 }}>Economic Risk Curve</div>
              {evaluation.risk_curve.map(point => (
                <div key={point.horizon_seconds} style={{ display: 'flex', justifyContent: 'space-between', borderBottom: '1px solid #313244', padding: '7px 0', fontSize: 13 }}>
                  <span style={{ color: '#cdd6f4' }}>T+{point.horizon_seconds}s</span>
                  <span style={{ color: '#f38ba8' }}>${point.estimated_risk_usd.toLocaleString()}</span>
                </div>
              ))}
            </div>
          </div>

          <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(320px, 1fr))', gap: 16, marginTop: 16 }}>
            <div>
              <div style={{ color: '#6c7086', fontSize: 12, marginBottom: 8 }}>Causal Timeline</div>
              {evaluation.causal_timeline.length === 0 ? (
                <div style={{ color: '#6c7086', fontSize: 13 }}>No causal sequence was reconstructed for run #{runId}.</div>
              ) : evaluation.causal_timeline.map((item, i) => (
                <div key={`${item.order_index}-${i}`} style={{ borderLeft: '2px solid #45475a', padding: '0 0 10px 12px' }}>
                  <div style={{ color: '#89b4fa', fontSize: 12 }}>T+{fmt(item.offset_seconds, 4)}s / order {item.order_index.toLocaleString()}</div>
                  <div style={{ color: '#cdd6f4', fontSize: 13 }}>
                    {item.event.split(';').map(part => (
                      <div key={part.trim()}>{part.trim()}</div>
                    ))}
                  </div>
                  {item.event.includes(';') && (
                    <div style={{ color: '#6c7086', fontSize: 11 }}>Simultaneous evidence at the same order index.</div>
                  )}
                  <div style={{ color: '#89b4fa', fontSize: 12 }}>
                    Step {i + 1} / Order {item.order_index.toLocaleString()} / T+{fmt(item.offset_seconds, 4)}s
                  </div>
                  <div style={{ color: '#6c7086', fontSize: 12 }}>
                    {item.detail.split(' / ').map(part => (
                      <div key={part.trim()}>{part.trim()}</div>
                    ))}
                  </div>
                </div>
              ))}
            </div>
            <div>
              <div style={{ color: '#6c7086', fontSize: 12, marginBottom: 8 }}>Intervention Simulator</div>
              <div style={{ color: '#6c7086', fontSize: 11, marginBottom: 8 }}>
                Prediction confidence {fmt(rootCauseConfidence, 1)}% - mitigation uncertainty 15% = intervention confidence {fmt(interventionConfidence, 1)}%.
              </div>
              {evaluation.recommended_interventions.map(item => (
                <div key={item.action} style={{ borderBottom: '1px solid #313244', padding: '8px 0' }}>
                  <div style={{ color: '#cdd6f4', fontSize: 13, fontWeight: 700 }}>{item.action}</div>
                  <div style={{ color: '#a6e3a1', fontSize: 12 }}>
                    expected p99 -{fmt(item.expected_p99_reduction_pct)}% / throughput +{fmt(item.expected_throughput_gain_pct)}%
                  </div>
                  <div style={{ color: '#6c7086', fontSize: 12, marginTop: 3 }}>{item.rationale}</div>
                  <div style={{ color: '#6c7086', fontSize: 11, marginTop: 3 }}>
                    estimated confidence {fmt(interventionConfidence, 0)}% / supporting rows {evidenceCount.toLocaleString()} / {methodShort}
                  </div>
                </div>
              ))}
            </div>
          </div>
        </div>
      )}

      {!noEvidence && <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(320px, 1fr))', gap: 20, marginBottom: 20 }}>
        <div style={{ background: '#181825', borderRadius: 8, padding: 18, minWidth: 0 }}>
          <h3 style={{ color: '#cba6f7', fontSize: 15, marginTop: 0 }}>Online Regime Distance</h3>
          <div style={{ color: isDerivedEvidence ? '#f9e2af' : '#6c7086', fontSize: 12, marginBottom: 8 }}>
            {isDerivedEvidence ? 'Derived from spike telemetry.' : 'Native measured degradation snapshots.'}
          </div>
          <ResponsiveContainer width="100%" height={280}>
            <LineChart data={chartData} margin={{ top: 5, right: 20, left: 8, bottom: 5 }}>
              <CartesianGrid strokeDasharray="3 3" stroke="#313244" />
              <XAxis dataKey="order" tick={{ fill: '#6c7086', fontSize: 11 }} />
              <YAxis yAxisId="left" tick={{ fill: '#6c7086', fontSize: 11 }} domain={[0, 100]} />
              <YAxis yAxisId="right" orientation="right" tick={{ fill: '#6c7086', fontSize: 11 }} />
              <Tooltip contentStyle={{ background: '#1e1e2e', border: '1px solid #45475a', borderRadius: 8 }} />
              <Line yAxisId="left" type="monotone" dataKey="health" stroke="#a6e3a1" dot={false} strokeWidth={2} />
              <Line yAxisId="right" type="monotone" dataKey="d2" stroke="#f38ba8" dot={false} strokeWidth={2} />
            </LineChart>
          </ResponsiveContainer>
        </div>

        <div style={{ background: '#181825', borderRadius: 8, padding: 18, minWidth: 0 }}>
          <h3 style={{ color: '#cba6f7', fontSize: 15, marginTop: 0 }}>Causal Attribution</h3>
          <div style={{ color: isDerivedEvidence ? '#f9e2af' : '#6c7086', fontSize: 12, marginBottom: 8 }}>
            {isDerivedEvidence ? 'Derived from spike telemetry attribution.' : 'Native measured attribution.'}
          </div>
          <ResponsiveContainer width="100%" height={280}>
            <BarChart data={attributionData} layout="vertical" margin={{ top: 5, right: 18, left: 88, bottom: 5 }}>
              <CartesianGrid strokeDasharray="3 3" stroke="#313244" horizontal={false} />
              <XAxis type="number" tick={{ fill: '#6c7086', fontSize: 11 }} />
              <YAxis type="category" dataKey="name" tick={{ fill: '#6c7086', fontSize: 10 }} width={92} />
              <Tooltip contentStyle={{ background: '#1e1e2e', border: '1px solid #45475a', borderRadius: 8 }} formatter={(v: number) => [`${fmt(v)}%`, 'Attribution']} />
              <Bar dataKey="pct" radius={[0, 4, 4, 0]}>
                {attributionData.map((_, i) => <Cell key={i} fill={palette[i]} />)}
              </Bar>
            </BarChart>
          </ResponsiveContainer>
        </div>
      </div>}

      <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(300px, 1fr))', gap: 20 }}>
        <div style={{ background: '#181825', borderRadius: 8, padding: 18 }}>
          <h3 style={{ color: '#cba6f7', fontSize: 15, marginTop: 0 }}>Regime Transitions</h3>
          {events.length === 0 ? (
            <div style={{ color: '#6c7086', fontSize: 13 }}>No regime transitions recorded for this run.</div>
          ) : transitionGroups.slice(0, 24).map(group => (
            <div key={group.first.event_id} style={{ borderBottom: '1px solid #313244', padding: '10px 0' }}>
              <div style={{ color: '#cdd6f4', fontSize: 13 }}>
                Order {group.first.order_index.toLocaleString()}
                {group.count > 1 ? `-${group.last.order_index.toLocaleString()}` : ''}
                {' / '}
                {group.first.old_regime_label} to {group.last.new_regime_label}
              </div>
              <div style={{ color: '#a6adc8', fontSize: 12, marginTop: 4 }}>
                {group.count > 1
                  ? `Collapsed ${group.count} rapid oscillations within a 1,000-order dwell window.`
                  : group.first.description}
              </div>
            </div>
          ))}
          {transitionGroups.length > 24 && (
            <div style={{ color: '#6c7086', fontSize: 12, marginTop: 10 }}>
              Showing 24 grouped transitions from {events.length.toLocaleString()} raw transitions. Nearby healthy/degraded oscillations are collapsed for readability.
            </div>
          )}
        </div>

        <div style={{ background: '#181825', borderRadius: 8, padding: 18 }}>
          <h3 style={{ color: '#cba6f7', fontSize: 15, marginTop: 0 }}>Postmortem</h3>
          <table style={{ width: '100%', borderCollapse: 'collapse', fontSize: 13 }}>
            <tbody>
              <tr><td style={{ color: '#6c7086', padding: '7px 0' }}>Run</td><td style={{ color: '#cdd6f4', textAlign: 'right' }}>#{runId}</td></tr>
              <tr><td style={{ color: '#6c7086', padding: '7px 0' }}>Scenario</td><td style={{ color: '#cdd6f4', textAlign: 'right' }}>{postmortem?.regime ?? 'unknown'}</td></tr>
              <tr><td style={{ color: '#6c7086', padding: '7px 0' }}>Severity</td><td style={{ color, textAlign: 'right' }}>{displaySeverity}</td></tr>
              <tr><td style={{ color: '#6c7086', padding: '7px 0' }}>Snapshots</td><td style={{ color: '#cdd6f4', textAlign: 'right' }}>{timeline.length.toLocaleString()}</td></tr>
              <tr><td style={{ color: '#6c7086', padding: '7px 0' }}>Transitions</td><td style={{ color: '#cdd6f4', textAlign: 'right' }}>{events.length.toLocaleString()}</td></tr>
            </tbody>
          </table>
        </div>
      </div>
    </div>
  );
}
