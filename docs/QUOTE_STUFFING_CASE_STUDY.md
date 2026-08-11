# Quote Stuffing Incident Case Study

## Incident

- Run: `215`
- Scenario: `quote_stuffing`
- Injected failure: `cancel_storm`
- Config: `quote_stuffing_cancel_storm_baseline_031`
- Observed p99: `783` ns
- Observed throughput: `5662061` op/s

## Early Warning

- Prediction state: `EARLY_WARNING`
- Warning order: `500`
- First observed spike order: `5048`
- Warning lead time: `0.803 ms`
- Confidence: `99.0%`
- Predicted breach horizon: `5.000` seconds
- Top attribution drivers: heartbeat_wobble 88.1%, fill_variance 11.1%, cancel_skew 0.8%

## Predicted Economic Impact

- Estimated loss proxy: `$360.20`
- Counterfactual observed loss proxy: `$0.23`

## Recommended Mitigation

- Recommended action: `throttle cancels by 15%`
- Predicted p99 after mitigation: `516` ns
- Predicted spike count after mitigation: `2`
- Predicted economic loss after mitigation: `$0.14`

## Actual Outcome

- Paired mitigation run: `216`
- Actual p99 after mitigation: `509` ns
- Actual p99 reduction: `34.99%`
- Counterfactual prediction error: `38.79%`

## Evidence Visuals

![Counterfactual replay](../artifacts/degradation_224/counterfactual_215.svg)

![Confidence calibration](../artifacts/degradation_224/confidence_calibration.svg)

![Lead time histogram](../artifacts/degradation_224/lead_time_histogram.svg)

## Interview Narrative

The system detected quote-stuffing/cancel-storm degradation before the first observed latency spike breach, attributed the warning to queue and timing stress signals, ranked `throttle cancels by 15%` as the best intervention, then compared that prediction against a paired mitigated replay. The paired outcome gives the incident a closed loop: warning, forecast, intervention, replay, actual result, and prediction error.
