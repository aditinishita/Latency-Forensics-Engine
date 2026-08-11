# Predictive Degradation Architecture

This page is the one-slide view of the degradation subsystem.

```mermaid
flowchart TD
    A["Matching Engine<br/>price-time priority + risk layer"] --> B["Zero-Allocation Telemetry Buffer<br/>fixed-capacity snapshots + events"]
    B --> C["Spike Forensics<br/>queue / match / OS / allocator attribution"]
    B --> D["Feature Extractor<br/>ack latency, fill variance, cancel skew,<br/>queue entropy, heartbeat wobble, system lag"]
    D --> E["Joint Distribution Tracker<br/>EWMA mean + covariance"]
    E --> F["Mahalanobis Regime Detector<br/>latent multivariate shift detection"]
    F --> G["Causal Attribution<br/>top contributors by feature contribution"]
    G --> H["Forecast Engine<br/>lead time, breach probability, expected breach time"]
    H --> I["Economic Risk Model<br/>missed fills, spread loss, opportunity cost"]
    I --> J["Intervention Simulator<br/>ranked mitigations + expected p99/throughput impact"]
    J --> K["Counterfactual Replayer<br/>observed vs intervention candidates vs paired actuals"]
    K --> L["Evidence Reports<br/>forecast error, calibration, intervention accuracy,<br/>failure injection matrix"]
```

## Design Invariants

- Matching-thread telemetry is bounded and fixed-capacity.
- Predictor state is derived from multivariate drift, not single absolute thresholds.
- Every warning should answer four questions: what changed, when will it breach, what could it cost, and what action ranks highest.
- Evidence artifacts are generated from completed runs, not hand-written claims.

## Interview Questions To Be Ready For

- Why use Mahalanobis distance instead of independent thresholds?
- How is confidence calibrated against observed breach frequency?
- How is expected breach time evaluated against actual breach time?
- How are intervention predictions validated against paired mitigation runs?
- How does the counterfactual replayer avoid look-ahead bias?

