# System Certification Report

| Check | Implementation | Measured Evidence |
|---|---|---|
| Latency | READY | PASS |
| Benchmark machine profile | READY | PASS |
| Latency regression gate | READY | FAIL |
| Zero allocation | READY | PASS |
| Flamegraph | READY | READY_TO_RUN |
| eBPF probes | READY | PASS |
| Replay framework | READY | PASS |
| Replay deterministic | READY | READY_TO_RUN |
| Packet recovery | READY | PASS |
| NUMA safe | READY | READY_TO_RUN |
| Failure recovery | READY | PASS |
| Calibration | READY | PASS |

Implementation READY means the code/script path exists in this checkout.
Measured Evidence READY_TO_RUN means the artifact producer exists, but the Linux benchmark run has not been executed in this checkout.
