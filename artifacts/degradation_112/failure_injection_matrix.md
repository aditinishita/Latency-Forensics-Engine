# Failure Injection Matrix

| failure | scenario | inject_failure | runs | observed_outcomes | p50_lead_time_s | p90_lead_time_s | min_lead_time_s | median_lead_time_s | precision | recall | false_alarm_rate | missed_breach_rate | avg_confidence | avg_economic_risk_usd | recommended_intervention |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| CPU starvation | normal | cpu_jitter | 16 | 15 | 0.003231 | 0.006379 | 0.000497 | 0.003231 | 1.0 | 1.0 | 0.0 | 0.0 | 99.0 | 2281.73 | move matching core |
| Scheduler migration | normal | cpu_jitter | 16 | 15 | 0.003231 | 0.006379 | 0.000497 | 0.003231 | 1.0 | 1.0 | 0.0 | 0.0 | 99.0 | 2281.73 | pin engine thread |
| Memory pressure | normal | allocator_stall | 16 | 16 | 0.002864 | 0.007628 | 0.000301 | 0.003335 | 1.0 | 1.0 | 0.0 | 0.0 | 99.0 | 2211.5 | increase pool headroom |
| Queue explosion | liquidity_drought | queue_saturation | 16 | 15 | 0.002696 | 0.00663 | 2.9e-05 | 0.002696 | 1.0 | 1.0 | 0.0 | 0.0 | 99.0 | 1454.84 | enable protective throttling |
| Risk-layer slowdown | opening_burst | risk_explosion | 16 | 16 | 0.002014 | 0.003097 | 0.000335 | 0.002049 | 1.0 | 1.0 | 0.0 | 0.0 | 99.0 | 1162.74 | risk cached fast path |
| Cancel storm | quote_stuffing | cancel_storm | 32 | 32 | 0.000716 | 0.001864 | 3.4e-05 | 0.000716 | 0.969 | 1.0 | 0.031 | 0.0 | 99.0 | 1251.09 | throttle cancels by 15% |
| Market-data burst | flash_crash | kafka_slowdown | 16 | 16 | 0.001235 | 0.00637 | 4.9e-05 | 0.001852 | 1.0 | 1.0 | 0.0 | 0.0 | 99.0 | 1663.04 | raise feed consumer priority |
