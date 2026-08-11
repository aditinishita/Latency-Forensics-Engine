# Counterfactual Replay Run 5

| rank | action | degradation_class | predicted_p99_ns | predicted_throughput | predicted_spikes | predicted_economic_loss_usd | paired_run_id | actual_p99_ns | prediction_error_pct |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | observed | QUEUE_CONGESTION | 978 | 18005628 | 7 | 0.33 |  |  |  |
| 1 | throttle cancels by 15% | QUEUE_CONGESTION | 645 | 19446078 | 4 | 0.2 | 6 | 1026 | 37.13 |
| 2 | enable toxic sweep defense | QUEUE_CONGESTION | 841 | 18410754 | 6 | 0.28 | 6 | 1026 | 18.03 |
| 3 | move matching core | QUEUE_CONGESTION | 859 | 18734855 | 6 | 0.28 | 6 | 1026 | 16.28 |
| 4 | risk cached fast path | QUEUE_CONGESTION | 881 | 19139982 | 6 | 0.29 | 6 | 1026 | 14.13 |
| 5 | disable expensive telemetry | QUEUE_CONGESTION | 907 | 18491779 | 6 | 0.3 | 6 | 1026 | 11.6 |
