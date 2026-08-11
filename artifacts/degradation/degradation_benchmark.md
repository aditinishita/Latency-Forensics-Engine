# Degradation Replay Benchmark

| Scenario | Run | State | Class | Lead Time | Precision | Recall | False Alarm | Missed Breach | Top Causes | Est. Risk |
|---|---:|---|---|---:|---:|---:|---:|---:|---|---:|
| Flash Crash | 56 | EARLY_WARNING | CPU_CONTENTION | 0.000128s | 1.0 | 1.0 | 0.0 | 0.0 | heartbeat_wobble:90.2%; fill_variance:9.4%; cancel_skew:0.3% | $118.17 |
| Liquidity Vacuum | 52 | EARLY_WARNING | MARKET_STRESS | 0.000430s | 1.0 | 1.0 | 0.0 | 0.0 | fill_variance:76.6%; heartbeat_wobble:23.3%; queue_entropy:0.1% | $238.55 |
| Quote Stuffing | 55 | EARLY_WARNING | MARKET_STRESS | 0.000928s | 1.0 | 1.0 | 0.0 | 0.0 | fill_variance:60.6%; heartbeat_wobble:39.3%; cancel_skew:0.1% | $1,125.59 |
| Opening Auction Burst | 53 | EARLY_WARNING | MARKET_STRESS | 0.000586s | 1.0 | 1.0 | 0.0 | 0.0 | fill_variance:72.4%; heartbeat_wobble:27.5%; queue_entropy:0.1% | $307.61 |
| Risk Breach Drill | 53 | EARLY_WARNING | MARKET_STRESS | 0.000586s | 1.0 | 1.0 | 0.0 | 0.0 | fill_variance:72.4%; heartbeat_wobble:27.5%; queue_entropy:0.1% | $307.61 |

Interpretation:
- `EARLY_WARNING` means the predictor warned before the first observed latency spike breach.
- `INSUFFICIENT_OUTCOME` means the run produced a warning but no confirmed breach or false alarm outcome.
- Estimated risk is a lightweight execution-cost proxy, not a P&L accounting system.
