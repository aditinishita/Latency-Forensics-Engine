# Latency Forensics Engine — Design

## Overview

Single-machine, deterministic, instrumented limit order book engine.
Measures, records, and causally explains latency behaviour under controlled synthetic workloads.

## Architecture

```
Control Plane: ExperimentRunner → Config → EnvValidator → CalibratedClock
                    │
               Hot Path:
                    ├── OrderGenerator (xorshift128+, fixed seed)
                    ├── MatchingEngine<NullProbe>  (baseline, no overhead)
                    └── MatchingEngine<RecordingProbe> (instrumented)
                              │
                    ┌─────────┴──────────┐
                    │                    │
             PackedLatencyRecord[N]   FillLog ring → BinaryLog + SHA-256
             SpikeEvent[M]
                    │
               Cold Path:
                    ├── PostProcessor (O(N) percentiles via nth_element)
                    ├── SpikeClassifier (4 priority rules)
                    └── MetricsAggregator (pooled stddev, SNR, Welch t-test)
                              │
                         SQLite (WAL mode)
                              │
                    ┌─────────┴──────────┐
                    │                    │
              REST API (FastAPI)    React Frontend (5 screens)
```

## Key Design Decisions

### Zero Heap Allocation in Hot Path
NodePool slab allocator pre-allocates all OrderNode memory at startup.
alloc() and free() are O(1) stack operations (~3-5 cycles).

### Dual-Mode Engine Template
`MatchingEngine<NullProbe>` runs first for baseline (zero overhead).
`MatchingEngine<RecordingProbe>` runs second with full 6-timestamp instrumentation.
Overhead = (p50_instrumented / baseline_avg) - 1.0. Must stay < 20%.

### Price-Indexed Array Book
bids_[4096] and asks_[4096] are flat arrays indexed by (price - min_price).
FIFO within each price level via intrusive linked list of NodePool nodes.
Two PriceLevels (32B each) fit in one 64B cache line.

### CancelMap: Backward-Shift Deletion
Robin Hood open-addressing map with Fibonacci hashing.
CRITICAL: tombstone deletion accumulates and causes systematic p99 growth after ~100K removes.
Backward-shift deletion preserves probe chains.

### Determinism Guarantee
Same seed → same xorshift128+ sequence → identical Order[] array → identical fills → identical SHA-256.

## Spike Classification Rules (priority order)
1. ALLOCATOR_STALL: node_pool_remaining < 1000
2. OS_INTERFERENCE: total > 10µs AND queue_depth==0 AND queue_wait < p99_queue
3. QUEUE_BACKLOG: queue_wait > 3×p99_queue AND queue_depth > 0
4. MATCH_PATHOLOGY: match_latency > 3×p99_match AND queue_wait ≤ 2×p99_queue
5. UNKNOWN: no rule matched
