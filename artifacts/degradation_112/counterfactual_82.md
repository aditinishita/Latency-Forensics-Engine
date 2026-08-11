# Counterfactual Replay Run 82

| rank | action | degradation_class | predicted_p99_ns | predicted_throughput | predicted_spikes | predicted_economic_loss_usd | paired_run_id | actual_p99_ns | prediction_error_pct |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | observed | QUEUE_CONGESTION | 769 | 18797762 | 2 | 0.18 |  |  |  |
| 1 | throttle cancels by 15% | QUEUE_CONGESTION | 507 | 20301582 | 1 | 0.11 | 111 | 727 | 30.26 |
| 2 | enable toxic sweep defense | QUEUE_CONGESTION | 661 | 19220711 | 1 | 0.15 | 111 | 727 | 9.08 |
| 3 | move matching core | QUEUE_CONGESTION | 675 | 19559071 | 1 | 0.15 | 111 | 727 | 7.15 |
| 4 | risk cached fast path | QUEUE_CONGESTION | 692 | 19982021 | 1 | 0.16 | 111 | 727 | 4.81 |
| 5 | disable expensive telemetry | QUEUE_CONGESTION | 713 | 19305301 | 1 | 0.17 | 111 | 727 | 1.93 |
