# Counterfactual Replay Run 215

| rank | action | degradation_class | predicted_p99_ns | predicted_throughput | predicted_spikes | predicted_economic_loss_usd | paired_run_id | actual_p99_ns | prediction_error_pct |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | observed | QUEUE_CONGESTION | 783 | 5662061 | 4 | 0.23 |  |  |  |
| 1 | throttle cancels by 15% | QUEUE_CONGESTION | 516 | 6115025 | 2 | 0.14 | 223 | 843 | 38.79 |
| 2 | enable toxic sweep defense | QUEUE_CONGESTION | 673 | 5789457 | 3 | 0.19 | 223 | 843 | 20.17 |
| 3 | move matching core | QUEUE_CONGESTION | 687 | 5891374 | 3 | 0.2 | 223 | 843 | 18.51 |
| 4 | risk cached fast path | QUEUE_CONGESTION | 705 | 6018770 | 3 | 0.21 | 223 | 843 | 16.37 |
| 5 | disable expensive telemetry | QUEUE_CONGESTION | 726 | 5814936 | 3 | 0.21 | 223 | 843 | 13.88 |
