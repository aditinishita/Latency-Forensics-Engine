# Failure Injection Matrix

| failure | scenario | inject_failure | runs | observed_outcomes | p50_lead_time_s | p90_lead_time_s | min_lead_time_s | median_lead_time_s | precision | recall | false_alarm_rate | missed_breach_rate | avg_confidence | avg_economic_risk_usd | recommended_intervention |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| CPU starvation | normal | cpu_jitter | 32 | 31 | 0.004318 | 0.008021 | 6.8e-05 | 0.004318 | 1.0 | 1.0 | 0.0 | 0.0 | 99.0 | 2244.72 | move matching core |
| Scheduler migration | normal | cpu_jitter | 32 | 31 | 0.004318 | 0.008021 | 6.8e-05 | 0.004318 | 1.0 | 1.0 | 0.0 | 0.0 | 99.0 | 2244.72 | pin engine thread |
| Memory pressure | normal | allocator_stall | 32 | 32 | 0.003957 | 0.012566 | 3.4e-05 | 0.004015 | 1.0 | 1.0 | 0.0 | 0.0 | 99.0 | 2357.8 | increase pool headroom |
| Queue explosion | liquidity_drought | queue_saturation | 32 | 31 | 0.00227 | 0.007084 | 0.000106 | 0.00227 | 1.0 | 1.0 | 0.0 | 0.0 | 99.0 | 1912.43 | enable protective throttling |
| Risk-layer slowdown | opening_burst | risk_explosion | 32 | 31 | 0.002913 | 0.004738 | 0.000655 | 0.002913 | 1.0 | 1.0 | 0.0 | 0.0 | 99.0 | 1355.97 | risk cached fast path |
| Cancel storm | quote_stuffing | cancel_storm | 64 | 64 | 0.001016 | 0.003567 | 5e-06 | 0.001016 | 0.922 | 1.0 | 0.078 | 0.0 | 99.0 | 1739.96 | throttle cancels by 15% |
| Market-data burst | flash_crash | kafka_slowdown | 32 | 32 | 0.003399 | 0.006889 | 7.6e-05 | 0.003419 | 1.0 | 1.0 | 0.0 | 0.0 | 99.0 | 2031.54 | raise feed consumer priority |
