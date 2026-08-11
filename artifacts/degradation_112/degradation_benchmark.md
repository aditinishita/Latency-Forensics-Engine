# Degradation Replay Benchmark

| Scenario | Run | State | Class | Lead Time | Precision | Recall | False Alarm | Missed Breach | Top Causes | Est. Risk |
|---|---:|---|---|---:|---:|---:|---:|---:|---|---:|
| Flash Crash | 112 | EARLY_WARNING | MARKET_STRESS | 0.004962s | 1.0 | 1.0 | 0.0 | 0.0 | fill_variance:74.5%; heartbeat_wobble:25.4%; ack_latency:0.0% | $1,911.25 |
| Liquidity Vacuum | 108 | EARLY_WARNING | MARKET_STRESS | 0.004480s | 1.0 | 1.0 | 0.0 | 0.0 | fill_variance:66.6%; heartbeat_wobble:33.3%; queue_entropy:0.1% | $1,450.63 |
| Quote Stuffing | 111 | EARLY_WARNING | MARKET_STRESS | 0.000316s | 1.0 | 1.0 | 0.0 | 0.0 | fill_variance:82.7%; heartbeat_wobble:17.3%; ack_latency:0.0% | $664.33 |
| Opening Auction Burst | 109 | EARLY_WARNING | MARKET_STRESS | 0.002427s | 1.0 | 1.0 | 0.0 | 0.0 | fill_variance:59.5%; heartbeat_wobble:40.3%; queue_entropy:0.1% | $1,173.74 |
| Risk Breach Drill | 109 | EARLY_WARNING | MARKET_STRESS | 0.002427s | 1.0 | 1.0 | 0.0 | 0.0 | fill_variance:59.5%; heartbeat_wobble:40.3%; queue_entropy:0.1% | $1,173.74 |

Interpretation:
- `EARLY_WARNING` means the predictor warned before the first observed latency spike breach.
- `INSUFFICIENT_OUTCOME` means the run produced a warning but no confirmed breach or false alarm outcome.
- Estimated risk is a lightweight execution-cost proxy, not a P&L accounting system.
