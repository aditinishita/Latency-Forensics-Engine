# Quote Stuffing Demo Playbook

Goal: show one memorable end-to-end workflow: detection, explanation, forecasting, intervention, and evidence.

## Scenario

Quote stuffing stresses cancel-heavy flow and matching metadata paths. The expected narrative is:

```text
Quote Stuffing starts
↓
queue entropy rises
↓
cancel skew rises
↓
EARLY_WARNING
↓
expected breach time is estimated
↓
economic loss is projected
↓
cancel throttling / matching-hotspot mitigation is recommended
↓
counterfactual replay ranks interventions
↓
paired mitigation run validates predicted p99 improvement
```

## Run The Baseline Drill

```bash
./build/bin/experiment_runner \
  --regime quote_stuffing \
  --inject-failure cancel_storm \
  --config-name quote_stuffing_cancel_storm_baseline \
  --num-orders 2000000 \
  --runs 5 \
  --warmups 1
```

## Run A Paired Mitigation

Use the available mitigation that best matches the system under test. For this repo, `toxic_defense` is the closest built-in protective policy.

```bash
./build/bin/experiment_runner \
  --regime quote_stuffing \
  --inject-failure cancel_storm \
  --config-name quote_stuffing_cancel_storm_mitigated \
  --sweep-policy toxic_defense \
  --num-orders 2000000 \
  --runs 5 \
  --warmups 1
```

## Generate Evidence

```bash
./scripts/generate_degradation_artifacts.sh latency.db .
```

Find the baseline run id:

```bash
sqlite3 latency.db "select run_id,config_name from runs where config_name like '%quote_stuffing_cancel_storm_baseline%' order by run_id desc limit 1;"
```

Then generate the counterfactual report:

```bash
python3 scripts/degradation_counterfactual_replayer.py --run-id <RUN_ID> --db latency.db --out-dir .
```

## Demo Checklist

- Open `failure_injection_matrix.md` and point to the Quote Stuffing / cancel storm row.
- Open `breach_forecast_accuracy.md` and show predicted vs actual breach time.
- Open `confidence_calibration.svg` and explain whether confidence is reliable.
- Open `intervention_accuracy.md` and show predicted vs actual mitigation impact.
- Open `counterfactual_<RUN_ID>.md` and show ranked interventions.

## Three-Minute Talk Track

1. This is a cancel-heavy quote-stuffing drill.
2. The engine sees cancel skew and queue entropy drift before p99 collapses.
3. The Mahalanobis detector emits `EARLY_WARNING` with causal attribution.
4. The forecast estimates breach timing and economic risk.
5. The intervention simulator ranks cancel throttling / hotspot mitigation.
6. The paired mitigation run validates whether the predicted p99 reduction was accurate.

