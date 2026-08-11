# Tail Latency Incident #001

## Summary

Worst observed packet-boundary event in the reduced Docker/WSL2 benchmark:

- Spike: 52,053 ns end-to-end
- Book update max: 51,335 ns
- Typical book update p50: 162 ns
- Book update p99: 481 ns
- Measured hot-path allocations: 0
- Replay/checksum state: normal

## Classification

Classification: environment jitter.

Most likely root cause: WSL2/Docker scheduler interruption or host-side pause during the measured loop.

## Evidence

- Allocation tracker reported 0 measured-path allocations.
- Market replay reported 0 measured allocations and 0 MB memory growth.
- The outlier is isolated: p99 book update was 481 ns while max was 51,335 ns.
- Benchmark environment was Docker Desktop on WSL2, not an isolated bare-metal Linux host.
- Hardware counters were unavailable, so cache/branch/kernel attribution cannot be proven from this run.

## Next Run

Rerun on bare-metal Linux with:

```bash
docker run --privileged \
  --cap-add SYS_ADMIN \
  --cap-add PERFMON \
  --security-opt seccomp=unconfined \
  ...
```

Expected additional evidence:

- context switches around the spike
- CPU migration events
- page faults
- IPC
- cache miss rate
- branch miss rate
