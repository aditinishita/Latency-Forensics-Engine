# Packet Boundary Latency

Messages: 10000

TSC calibration: 1.99535 cycles/ns

| Stage | p50 ns | p95 ns | p99 ns | p999 ns | max ns |
|---|---:|---:|---:|---:|---:|
| RX decode | 20 | 22 | 26 | 330 | 336 |
| ITCH parse | 26 | 32 | 86 | 340 | 531 |
| Book update | 162 | 310 | 481 | 807 | 51335 |
| Risk | 34 | 40 | 44 | 354 | 657 |
| End-to-end | 262 | 439 | 587 | 910 | 52053 |

## Allocation Proof

Warmup allocations are allowed for packet buffers, slabs, L3 state, and output vectors.

Measured path allocations: 0

Measured path bytes: 0

Hot path allocation-free: YES

## Hardware Counters

Not available in this run. Docker/WSL commonly blocks `perf_event_open`; rerun on Linux with `--privileged --cap-add SYS_ADMIN --cap-add PERFMON --security-opt seccomp=unconfined` or on bare metal for IPC/cache/branch evidence.

## Environment Note

This is a developer-laptop Docker/WSL2 benchmark, not exchange-tuned bare-metal evidence.
