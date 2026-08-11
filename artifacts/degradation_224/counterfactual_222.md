# Counterfactual Replay Run 222

| rank | action | degradation_class | predicted_p99_ns | predicted_throughput | predicted_spikes | predicted_economic_loss_usd | paired_run_id | actual_p99_ns | prediction_error_pct |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | observed | QUEUE_CONGESTION | 789 | 21467709 | 3 | 0.21 |  |  |  |
| 1 | throttle cancels by 15% | QUEUE_CONGESTION | 520 | 23185125 | 2 | 0.13 | 223 | 843 | 38.32 |
| 2 | enable toxic sweep defense | QUEUE_CONGESTION | 678 | 21950732 | 2 | 0.18 | 223 | 843 | 19.57 |
| 3 | move matching core | QUEUE_CONGESTION | 693 | 22337151 | 2 | 0.18 | 223 | 843 | 17.79 |
| 4 | risk cached fast path | QUEUE_CONGESTION | 710 | 22820174 | 2 | 0.19 | 223 | 843 | 15.78 |
| 5 | disable expensive telemetry | QUEUE_CONGESTION | 732 | 22047337 | 2 | 0.19 | 223 | 843 | 13.17 |
