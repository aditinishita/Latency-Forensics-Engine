# Counterfactual Replay Run 110

| rank | action | degradation_class | predicted_p99_ns | predicted_throughput | predicted_spikes | predicted_economic_loss_usd | paired_run_id | actual_p99_ns | prediction_error_pct |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | observed | QUEUE_CONGESTION | 545 | 26263009 | 4 | 0.18 |  |  |  |
| 1 | throttle cancels by 15% | QUEUE_CONGESTION | 359 | 28364049 | 2 | 0.11 | 111 | 727 | 50.62 |
| 2 | enable toxic sweep defense | QUEUE_CONGESTION | 468 | 26853926 | 3 | 0.15 | 111 | 727 | 35.63 |
| 3 | move matching core | QUEUE_CONGESTION | 478 | 27326660 | 3 | 0.15 | 111 | 727 | 34.25 |
| 4 | risk cached fast path | QUEUE_CONGESTION | 491 | 27917578 | 3 | 0.16 | 111 | 727 | 32.46 |
| 5 | disable expensive telemetry | QUEUE_CONGESTION | 505 | 26972110 | 3 | 0.17 | 111 | 727 | 30.54 |
