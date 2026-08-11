# Failure Injection Lab

Run each drill multiple times, then execute `python3 scripts/degradation_evidence_report.py`.

| Failure | Command fragment | Expected intervention |
|---|---|---|
| CPU starvation | `--regime normal --inject-failure cpu_jitter --config-name cpu_jitter_drill --runs 5 --warmups 1` | move matching core |
| Scheduler migration | `--regime normal --inject-failure cpu_jitter --config-name cpu_jitter_drill --runs 5 --warmups 1` | pin engine thread |
| Memory pressure | `--regime normal --inject-failure allocator_stall --config-name allocator_stall_drill --runs 5 --warmups 1` | increase pool headroom |
| Queue explosion | `--regime liquidity_drought --inject-failure queue_saturation --config-name queue_saturation_drill --runs 5 --warmups 1` | enable protective throttling |
| Risk-layer slowdown | `--regime opening_burst --inject-failure risk_explosion --config-name risk_explosion_drill --runs 5 --warmups 1` | risk cached fast path |
| Cancel storm | `--regime quote_stuffing --inject-failure cancel_storm --config-name cancel_storm_drill --runs 5 --warmups 1` | throttle cancels by 15% |
| Market-data burst | `--regime flash_crash --inject-failure kafka_slowdown --config-name kafka_slowdown_drill --runs 5 --warmups 1` | raise feed consumer priority |
