# Degradation Replay Benchmark

| Scenario | Run | State | Class | Lead Time | Precision | Recall | False Alarm | Missed Breach | Top Causes | Est. Risk |
|---|---:|---|---|---:|---:|---:|---:|---:|---|---:|
| Flash Crash | 224 | EARLY_WARNING | CPU_CONTENTION | 0.003487s | 1.0 | 1.0 | 0.0 | 0.0 | heartbeat_wobble:53.5%; fill_variance:46.4%; queue_entropy:0.1% | $2,508.11 |
| Liquidity Vacuum | 220 | EARLY_WARNING | MARKET_STRESS | 0.002027s | 1.0 | 1.0 | 0.0 | 0.0 | fill_variance:97.7%; heartbeat_wobble:2.3%; queue_entropy:0.0% | $1,892.88 |
| Quote Stuffing | 223 | EARLY_WARNING | MARKET_STRESS | 0.000184s | 1.0 | 1.0 | 0.0 | 0.0 | fill_variance:57.8%; heartbeat_wobble:41.9%; cancel_skew:0.2% | $248.05 |
| Opening Auction Burst | 221 | EARLY_WARNING | MARKET_STRESS | 0.004921s | 1.0 | 1.0 | 0.0 | 0.0 | fill_variance:79.6%; heartbeat_wobble:20.4%; queue_entropy:0.0% | $3,898.22 |
| Risk Breach Drill | 221 | EARLY_WARNING | MARKET_STRESS | 0.004921s | 1.0 | 1.0 | 0.0 | 0.0 | fill_variance:79.6%; heartbeat_wobble:20.4%; queue_entropy:0.0% | $3,898.22 |

Interpretation:
- `EARLY_WARNING` means the predictor warned before the first observed latency spike breach.
- `INSUFFICIENT_OUTCOME` means the run produced a warning but no confirmed breach or false alarm outcome.
- Estimated risk is a lightweight execution-cost proxy, not a P&L accounting system.
