# Population Stability

| population | runs | warnings | lead_samples | ece | ece_ci_low | ece_ci_high | ece_ci_width | brier_score | brier_ci_low | brier_ci_high | brier_ci_width | mean_lead_ms | mean_lead_ci_low | mean_lead_ci_high | mean_lead_ci_width | counterfactual_error_samples | mean_counterfactual_error_pct | counterfactual_error_ci_low | counterfactual_error_ci_high | counterfactual_error_ci_width |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 56 | 56 | 56 | 54 | 0.014286 | 0.003571 | 0.05 | 0.046429 | 0.034643 | 0.0025 | 0.082857 | 0.080357 | 2.687902 | 1.987209 | 3.525857 | 1.538648 | 16 | 25.1775 | 18.01375 | 32.524375 | 14.510625 |
| 112 | 112 | 112 | 109 | 0.023214 | 0.003571 | 0.05 | 0.046429 | 0.026607 | 0.0025 | 0.05875 | 0.05625 | 2.388699 | 1.951258 | 2.851129 | 0.899871 | 32 | 24.429063 | 20.619062 | 28.724062 | 8.105 |
| 224 | 224 | 224 | 216 | 0.014286 | 0.000893 | 0.036607 | 0.035714 | 0.034643 | 0.014554 | 0.05875 | 0.044196 | 3.340388 | 2.951419 | 3.813586 | 0.862167 | 64 | 29.393281 | 25.508281 | 33.163125 | 7.654844 |

Interpretation:
- CI width should contract as run population grows.
- Stable point estimates across 112/224/448 runs are stronger evidence than a single large run.
