# Measurement Methodology

## TSC Calibration
- 5 samples against CLOCK_MONOTONIC_RAW (each ~100ms spin)
- Median returned (rejects OS-interrupt outliers)
- Result stored as tsc_ghz_ for all ns conversions
- Required: invariant TSC (CPUID 0x80000007 bit 8)

## Instrumentation Points
| Stage         | Timestamp | Delta Stored        |
|---------------|-----------|---------------------|
| Ingress       | t0        | —                   |
| Queue Enter   | t1        | ingress_to_queue    |
| Queue Exit    | t2        | queue_wait          |
| Match Start   | t3        | —                   |
| Match End     | t4        | match_latency       |
| Publish       | t5        | publish_latency     |

## Overhead Budget
- Instrumentation overhead must be < 20% of baseline
- If exceeded: reduce spike_sample_rate or investigate cache pressure from records[] array

## Stability Check
- Split PackedLatencyRecord[] in half
- Compute p99 of each half
- stability_ratio = max(p1, p2) / min(p1, p2)
- Flag run if ratio > 1.15 (warmup still in progress)

## A/B Experiment Protocol
- 2 warmup runs (discarded)
- 7 measurement runs: A B A B A B A (interleaved — NEVER blocked AAAA BBBB)
- SNR = |median_A_p99 - median_B_p99| / pooled_stddev
- Welch's t-test p-value via erfc approximation
- SIGNIFICANT = SNR > 2.0 AND p < 0.01
