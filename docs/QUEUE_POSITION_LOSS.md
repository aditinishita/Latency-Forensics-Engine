# Queue Position Loss Engine

The queue position model translates infrastructure degradation into execution impact.

The degradation evaluation endpoint now reports:

- expected queue position loss
- expected fill probability loss
- expected adverse selection cost
- expected spread capture loss

Example response fields:

```json
{
  "queue_position_impact": {
    "expected_queue_position_loss": 47,
    "expected_fill_probability_loss_pct": 12.4,
    "expected_adverse_selection_cost_usd": 18400.0,
    "expected_spread_capture_loss_usd": 21300.0
  }
}
```

The model uses warning lead orders, confidence, queue pressure, queue entropy, cancel skew, and fill variance. It is intentionally an execution-risk proxy, not a broker-grade fill simulator.

## Why It Matters

Latency is an infrastructure symptom. Queue position and fill probability are trading outcomes.

This model lets the incident workflow say:

```text
Current degradation:
p99 +40%
throughput -18%

Expected queue position loss:
47 places

Expected fill probability:
-12.4%

Expected spread capture loss:
$21,300
```

