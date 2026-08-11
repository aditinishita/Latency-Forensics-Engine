# Counterfactual Replay Run 54

| rank | action | degradation_class | predicted_p99_ns | predicted_throughput | predicted_spikes | predicted_economic_loss_usd | paired_run_id | actual_p99_ns | prediction_error_pct |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | observed | QUEUE_CONGESTION | 1050 | 18993688 | 6 | 0.3 |  |  |  |
| 1 | throttle cancels by 15% | QUEUE_CONGESTION | 692 | 20513183 | 4 | 0.19 | 55 | 739 | 6.36 |
| 2 | enable toxic sweep defense | QUEUE_CONGESTION | 903 | 19421045 | 5 | 0.25 | 55 | 739 | 22.19 |
| 3 | move matching core | QUEUE_CONGESTION | 922 | 19762932 | 5 | 0.26 | 55 | 739 | 24.76 |
| 4 | risk cached fast path | QUEUE_CONGESTION | 946 | 20190290 | 5 | 0.27 | 55 | 739 | 28.01 |
| 5 | disable expensive telemetry | QUEUE_CONGESTION | 974 | 19506517 | 5 | 0.28 | 55 | 739 | 31.8 |
