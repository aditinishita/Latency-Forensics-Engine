# Incident Time Machine

Incident Time Machine persists forensic frames whenever the degradation predictor leaves the healthy regime.

Each frame captures:

- feature vector and attribution vector
- book state: best bid/ask, spread, top-level volume/order count
- queue state: pressure and entropy
- risk state: checked orders, rejects, auction halts
- CPU/system proxies: heartbeat wobble and system lag
- prediction state: Mahalanobis distance, health, regime, horizon

## API

List incidents for a run:

```bash
curl http://localhost:8000/api/v1/incidents/42
```

Replay a specific incident:

```bash
curl "http://localhost:8000/api/v1/incidents/42/1/replay?speed=10"
```

Compare historical incident state to the current/latest incident state:

```bash
curl http://localhost:8000/api/v1/incidents/42/1/compare
```

Find similar historical incidents:

```bash
curl http://localhost:8000/api/v1/incidents/42/1/similar
```

The compare response returns:

```text
historical_state
current_state
delta
```

This supports the intended workflow:

```text
incident
→ rewind
→ replay
→ compare
```

## Why It Matters

This lets an engineer answer:

- What did the book look like when the warning fired?
- Which features moved first?
- Did risk state or queue state change materially?
- How far is the current state from the historical failure state?
- Which counterfactual intervention should be replayed against this incident?
- Which prior incidents look similar, and how often did their mitigations work?
