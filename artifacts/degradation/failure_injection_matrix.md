# Failure Injection Matrix

| failure | scenario | inject_failure | runs | observed_outcomes | p50_lead_time_s | p90_lead_time_s | min_lead_time_s | median_lead_time_s | precision | recall | false_alarm_rate | missed_breach_rate | avg_confidence | avg_economic_risk_usd | recommended_intervention |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| CPU starvation | normal | cpu_jitter | 8 | 8 | 0.001256 | 0.01302 | 0.00034 | 0.002822 | 1.0 | 1.0 | 0.0 | 0.0 | 99.0 | 2356.28 | move matching core |
| Scheduler migration | normal | cpu_jitter | 8 | 8 | 0.001256 | 0.01302 | 0.00034 | 0.002822 | 1.0 | 1.0 | 0.0 | 0.0 | 99.0 | 2356.28 | pin engine thread |
| Memory pressure | normal | allocator_stall | 8 | 8 | 0.0017 | 0.010713 | 0.000251 | 0.001974 | 1.0 | 1.0 | 0.0 | 0.0 | 99.0 | 1475.81 | increase pool headroom |
| Queue explosion | liquidity_drought | queue_saturation | 8 | 8 | 0.001785 | 0.006198 | 3.2e-05 | 0.002216 | 1.0 | 1.0 | 0.0 | 0.0 | 99.0 | 1618.37 | enable protective throttling |
| Risk-layer slowdown | opening_burst | risk_explosion | 8 | 8 | 0.001506 | 0.005445 | 0.000224 | 0.001613 | 1.0 | 1.0 | 0.0 | 0.0 | 99.0 | 1383.78 | risk cached fast path |
| Cancel storm | quote_stuffing | cancel_storm | 16 | 16 | 0.000928 | 0.002459 | 0.000126 | 0.001058 | 0.875 | 1.0 | 0.125 | 0.0 | 99.0 | 1462.15 | throttle cancels by 15% |
| Market-data burst | flash_crash | kafka_slowdown | 8 | 8 | 0.001096 | 0.006205 | 1.5e-05 | 0.001624 | 1.0 | 1.0 | 0.0 | 0.0 | 99.0 | 1450.94 | raise feed consumer priority |
