# Latency Forensics Engine

Low-latency matching engine lab with real-time observability, scenario simulation, risk controls, and spike forensics.

## Quickstart (WSL)

```bash
cd /mnt/c/Users/Hp/Desktop/project5fe/latency-forensics
chmod +x scripts/*.sh
./scripts/bootstrap.sh
./scripts/start_stack.sh
```

Endpoints:
- API: `http://localhost:8000`
- Frontend: `http://localhost:5173`

Docker Compose alternative:

```bash
docker compose up -d --build
```

Verify the running stack:

```bash
curl http://localhost:8000/api/v1/runs?limit=3
curl http://localhost:8000/api/v1/risk/telemetry
curl http://localhost:8000/api/v1/degradation/evaluation/28
curl http://localhost:8000/api/v1/kernel/timeline/28?limit=2
```

Stop services:

```bash
./scripts/stop_stack.sh
```

## Architecture Diagram

```mermaid
flowchart LR
    A["React Frontend<br/>Live Dashboard / Simulator / Risk / Spikes / Kernel"] --> B["FastAPI Backend<br/>REST + SSE"]
    B --> C["experiment_runner (C++)<br/>run orchestration"]
    C --> D["Matching Engine (C++)<br/>hot path + probes + risk layer"]
    D --> E["SQLite (latency.db)<br/>runs / metrics / spikes / risk / degradation"]
    B --> K["Kernel Observer<br/>PSI / procfs / softirq / vmstat / cpufreq"]
    C --> F["logs/run_<id>.log<br/>live console stream"]
    B --> E
    B --> F
    B --> K
```

Degradation subsystem detail:

- [Predictive Degradation Architecture](docs/DEGRADATION_ARCHITECTURE.md)
- [Quote Stuffing Demo Playbook](docs/QUOTE_STUFFING_DEMO.md)
- [Quote Stuffing Incident Case Study](docs/QUOTE_STUFFING_CASE_STUDY.md)
- [Incident Time Machine](docs/INCIDENT_TIME_MACHINE.md)
- [Queue Position Loss Engine](docs/QUEUE_POSITION_LOSS.md)

## Dashboard Evidence Model

The dashboard deliberately separates live monitoring from forensic evidence.

| Context | Meaning |
|---|---|
| Live run | The run currently emitting SSE metrics/logs. It may still be running and may not have complete persisted evidence. |
| Evidence run | The completed run selected for degradation, latency, spike, microstructure, kernel, and comparison tabs. |

The live dashboard can show `Live run #N; evidence pinned to #M` when a new run is still executing. Evidence panels do not automatically jump to an incomplete run. This prevents mixed screenshots where one widget is reading a completed run and another widget is reading a just-started run.

The UI also separates:

| Evidence Type | Meaning |
|---|---|
| Measured evidence | Native rows emitted by the C++ runner or host observer and persisted in SQLite. |
| Derived inference | Reconstruction from stored spike telemetry when native degradation snapshots are absent. These rows are labeled as derived and should not be quoted as native kernel or engine measurements. |

Derived views exist to keep incident analysis useful on older runs, but the stronger claim is always the measured path.



## Benchmark Table

| Scenario | Throughput (op/s) | p50 (ns) | p99 (ns) | p99.9 (ns) | Notes |
|---|---:|---:|---:|---:|---|
| Baseline | 334,100 | 204 | 40,646 | 211,882 | Low instrumentation load |
| Flash Crash | 543,900 | 172 | 52,506 | 234,861 | High sweep stress |
| Opening Burst (risk on) | 292,700 | 160 | 117,000 | 338,000 | Venue-mode overhead |

Run repeatable benchmark:

```bash
./scripts/benchmark.sh flash_crash 5
```

## Packet Boundary Benchmark

The packet-boundary benchmark measures the full market-data-to-response path rather than only the matching loop:

```text
rte_mbuf
  -> zero-copy payload pointer
  -> ITCH parse
  -> L3 book update
  -> risk check
  -> response timestamp
```

Default run size is 10,000,000 synthetic ITCH add-order messages:

```bash
./scripts/run_packet_boundary_benchmark.sh
```

For a quick shakedown:

```bash
./scripts/run_packet_boundary_benchmark.sh 100000
```

The benchmark writes:

- `artifacts/perf/packet_boundary_latency.md`
- `artifacts/perf/packet_boundary_latency.csv`
- `artifacts/perf/latency_histogram.svg`

Reported stages:

| Stage | Meaning |
|---|---|
| RX decode | `rte_mbuf` to zero-copy payload pointer |
| ITCH parse | binary ITCH payload to normalized event |
| Book update | L3 reconstruction and order book mutation |
| Risk | exchange-style pre-response risk gate |
| End-to-end | packet arrival timestamp to response timestamp |

The benchmark also proves hot-path allocation behavior. Warmup allocations are allowed for packet buffers, preallocated slabs, L3 state, and output vectors. Once the measured loop starts, `AllocationTracker` overrides global `operator new` / `new[]`; any measured-path heap allocation increments the counter and causes the benchmark to exit with code `3`.

This is the evidence boundary for claims such as:

```text
Messages: 10,000,000
RX decode:    p50 ... ns, p99 ... ns
ITCH parse:   p50 ... ns, p99 ... ns
Book update:  p50 ... ns, p99 ... ns
Risk:         p50 ... ns, p99 ... ns
End-to-end:   p50 ... ns, p99 ... ns
Hot path allocation-free: YES
```

Do not publish packet-boundary latency claims from WSL-on-`/mnt/c` or an unpinned VM. Use bare-metal Linux or an isolated Linux host with stable CPU frequency, invariant TSC, and a release build.

The checked-in packet-boundary artifact is developer-laptop evidence from Docker Desktop on WSL2. It is useful for proving the benchmark harness and allocation behavior, but it is not exchange-tuned bare-metal evidence.

## Production Certification Gates

Latency claims are guarded by CI-style regression checks instead of single-run screenshots.

Run the packet benchmark and compare it against `ci/baseline_latency.json`:

```bash
./scripts/run_latency_regression_gate.sh
```

This writes `artifacts/perf/latency_distribution_report.md` and fails the command if p50/p99/p999 regress beyond the configured thresholds. The comparator is distribution-aware: it includes percentile regression, KS distance, Wasserstein distance, and tail divergence primitives so rare tail-shape changes are not hidden behind a stable median.

Generate the trading chaos matrix:

```bash
./scripts/run_chaos_matrix.sh
```

This writes `artifacts/certification/chaos_matrix.md` covering packet reorder, duplication, loss, sequence gaps, clock jumps, drift, NTP correction, auction halt, symbol halt, and market reopen recovery.

Generate the final certification report:

```bash
python3 scripts/generate_system_certification_report.py
```

This writes `artifacts/certification/SYSTEM_CERTIFICATION_REPORT.md` with:

- Latency
- Latency regression gate
- Zero allocation
- Replay deterministic
- Packet recovery
- NUMA safe
- Failure recovery
- Calibration

Run the full HFT certification suite on the Linux benchmark host:

```bash
./scripts/run_hft_certification_suite.sh
```

This captures:

- `artifacts/perf/benchmark_machine.md`: CPU, kernel, governor, isolated core, turbo/boost, NUMA, compiler, and build flags.
- `artifacts/perf/flamegraph_baseline.svg`: perf flamegraph for the packet-boundary baseline.
- `artifacts/perf/cache_profile.md`: cache/hot-path profile summary.
- `artifacts/perf/market_replay_scale.md`: replay framework report with throughput, checksum, allocations, memory growth, and crash count. Run with `REPLAY_MESSAGES=100000000` for the full 100M claim.
- `artifacts/perf/tail_spike_analysis.md`: investigation of the worst packet-boundary outlier and environment-jitter classification.
- `artifacts/certification/HFT_ENGINE_CERTIFICATION_REPORT.md`: final certification view.

Supporting production-safety modules:

- `ci/LatencyRegressionChecker.cpp`: CI gate for latency regressions.
- `ci/DistributionComparator.hpp`: KS, Wasserstein, and tail-divergence comparison helpers.
- `engine/runtime/CpuPinning.hpp`: core pinning for isolated-engine runs.
- `engine/runtime/ThreadAffinity.hpp`: affinity config and telemetry.
- `engine/runtime/NumaAllocator.hpp`: NUMA-aware allocation interface with portable fallback.
- `engine/time/ClockMonitor.hpp`: TSC/PTP drift and measurement-validity monitor.
- `engine/recovery/MarketDataRecoveryEngine.hpp`: stop-book/replay/resume feed recovery.
- `chaos/TradingChaosEngine.hpp`: trading-specific failure drills.
- `replay/ReplayCertificationEngine.hpp`: repeated-run deterministic replay certification.
- `strategy/StrategySandbox.hpp`: strategy latency/allocation/exception guard.
- `engine/degradation/TailRootCauseClassifier.hpp`: tail root-cause classifier for cache, branch, NUMA, kernel, allocation, and network failure modes.
- `ebpf/scheduler_trace.bpf.c`: scheduler migration evidence for incident timelines.
- `ebpf/irq_latency.bpf.c`: IRQ latency spikes.
- `ebpf/tcp_delay.bpf.c`: TCP retransmit/delay signals.

## Browser Regression and CI Validation

The dashboard has browser-level regression coverage because API data existing is not enough; charts must render, run context must stay pinned, and mobile layouts must remain readable.

Install frontend dependencies once:

```bash
cd frontend
npm install
npx playwright install chromium
```

Run the default browser suite against the running stack:

```bash
cd frontend
npm run test:e2e
```

The default suite runs Chromium desktop and mobile serially because the dashboard shares live SSE/backend state. It verifies:

- repeated tab switching
- evidence-run pinning while live runs update
- p99 component breakdown chart marks
- microstructure chart or polished empty-state rendering
- mobile horizontal-overflow protection
- browser console free of errors
- launch-to-persist and completion-to-UI-update timing

The suite writes timing evidence to:

```text
artifacts/browser/latest-performance.json
```

For an installed local browser matrix:

```bash
cd frontend
FULL_BROWSER_MATRIX=1 npm run test:e2e:matrix
```

That mode targets Chrome, Firefox, Edge, and mobile Chromium. Chrome/Edge channels must be installed on the host.

Run the repeatable concurrency validator against the Docker stack:

```bash
python3 scripts/stress_validate.py \
  --concurrent 10 \
  --sequential 25 \
  --orders 1500 \
  --settle-seconds 45
```

The stress validator fails on duplicate run IDs, missing metrics, persistence mismatches, timeouts, and SQLite lock symptoms. It is the permanent regression check for the launch/SQLite concurrency fixes.

Run a soak reliability check for longer-lived dashboard/backend sessions:

```bash
python3 scripts/soak_validate.py \
  --runs 100 \
  --orders 1000 \
  --docker-containers latency-forensics-backend-1 latency-forensics-frontend-1
```

The soak validator samples health checks, launch latency, completion latency, metrics persistence, SQLite lock logs, DB growth, and Docker CPU/memory when Docker CLI is available. It writes:

```text
artifacts/reliability/soak_latest.json
```

Docker CPU/memory samples are collected only when `soak_validate.py` runs from a host or WSL shell with Docker CLI access. The PowerShell CI path runs the soak inside the backend container for network portability, so it still validates health, persistence, DB growth, and lock symptoms but omits host Docker stats.

Run the CI-style end-to-end validation:

```bash
./scripts/ci_validate.sh
```

On Windows PowerShell:

```powershell
.\scripts\ci_validate.ps1
```

The CI validation flow builds the frontend, builds the native runner unless skipped, starts Docker Compose, waits for backend/frontend health, runs the stress validator inside the backend network, and runs the browser regression suite. Use `RUN_BROWSER=0 ./scripts/ci_validate.sh` or `.\scripts\ci_validate.ps1 -SkipBrowser` when browser binaries are unavailable. Use `RUN_SOAK=1 ./scripts/ci_validate.sh` or `.\scripts\ci_validate.ps1 -RunSoak` for the longer soak gate.

## Regime List

- `normal`
- `mixed`
- `adversarial`
- `flash_crash`
- `liquidity_drought`
- `quote_stuffing`
- `toxic_sweep`
- `cancel_storm`
- `opening_burst`

## Risk Controls

The risk layer supports:

- Kill switch (global reject)
- Max order size
- Fat-finger price deviation check
- Max notional
- Self-trade prevention flag
- Price collar
- Auction halt trigger (rolling sweep-depth window)

Telemetry per run persists to `runs` table:

- `risk_orders_checked`
- `risk_rejects`
- `risk_fat_finger_rejects`
- `risk_kill_rejects`
- `risk_notional_rejects`
- `risk_stp_rejects`
- `risk_collar_rejects`
- `risk_auction_halts`

Dashboard notes:

- Reject telemetry is persisted per run.
- The Risk tab displays live counters separately from latest completed per-run checks/rejects; it does not present persisted run counters as per-second rates unless a true timing window is available.
- Reject class breakdown includes both bars and explicit counts so text exports remain auditable.

## Kernel Evidence Correlation

The kernel evidence tab attaches host/runtime evidence to a selected evidence run:

- CPU pressure stall information from `/proc/pressure/cpu`
- memory and IO pressure stall information
- scheduler/process counters from `/proc/stat`
- softirq counters from `/proc/softirqs`
- page fault and NUMA counters from `/proc/vmstat`
- CPU frequency/governor when exposed by `/sys/devices/system/cpu/.../cpufreq`

If cpufreq is unavailable, the API reports `cpu_governor: "unknown"` rather than an empty value. Docker Desktop and WSL often do not expose full governor, IRQ, or bare-metal isolation evidence; the dashboard shows the available evidence instead of failing the whole page.

Kernel correlation is reported as evidence, not proof of causality:

| Correlation | Signal |
|---|---|
| Scheduler delay vs latency | CPU PSI plus blocked process pressure aligned to degradation distance |
| IRQ/SoftIRQ vs latency | softirq and NET_RX deltas aligned to degradation distance |
| Page faults vs latency | page fault and major fault deltas aligned to degradation distance |

Use bare-metal Linux with pinned cores, known IRQ affinity, stable CPU frequency, and repeated runs for publishable kernel-latency conclusions.

## 56-Run Failure-Injection Evaluation

The degradation subsystem is evaluated from a 56-run failure-injection population, not a single demo trace:

- 8,904 degradation snapshots
- 8,755 incident frames
- 1,889 latency spikes

Calibration:

- ECE: 0.014
- Brier score: 0.035
- 96.4% observed breach rate in the 90-100% confidence bucket

Bootstrap confidence intervals from the same population:

- ECE: 0.014286, 95% CI [0.003571, 0.050000]
- Brier score: 0.034643, 95% CI [0.002500, 0.082857]
- Overall mean warning lead: 2.688 ms, 95% CI [1.987, 3.526]

Population stability:

| Population | ECE | Brier Score | Mean Lead | Mean Lead CI Width |
|---:|---:|---:|---:|---:|
| 56 runs | 0.014286 | 0.034643 | 2.688 ms | 1.539 ms |
| 112 runs | 0.023214 | 0.026607 | 2.389 ms | 0.900 ms |
| 224 runs | 0.014286 | 0.034643 | 3.340 ms | 0.862 ms |

Counterfactual prediction-error convergence:

| Population | Mean Error | Error CI Width |
|---:|---:|---:|
| 56 runs | 25.18% | 14.51% |
| 112 runs | 24.43% | 8.11% |
| 224 runs | 29.39% | 7.65% |

Lead-time performance:

| Failure Family | Avg Warning Lead | p90 Warning Lead |
|---|---:|---:|
| CPU jitter | 4.905 ms | 13.020 ms |
| Allocator stalls | 3.254 ms | 10.713 ms |
| Queue saturation | 2.886 ms | 6.198 ms |
| Kafka/feed slowdown | 2.289 ms | 6.205 ms |
| Risk explosion | 2.255 ms | 5.445 ms |
| Cancel storms | 1.459 ms | 2.459 ms |

The engine tracks the joint distribution of market microstructure and infrastructure micro-signals, including order ack latency, fill variance, cancel skew, spread instability, queue entropy, heartbeat wobble, page faults, CPU migration, and socket backlog. An online Mahalanobis distance model detects latent regime shifts before observed latency spike breaches.

Telemetry is buffered in fixed-capacity memory during the run to preserve matching-thread cache affinity. Snapshots, incident frames, and regime transition events are persisted after the instrumented run exits the hot path, then exposed through the FastAPI degradation endpoints and the React Degradation tab.

The predictor is evaluated with lead-time evidence:

- first warning order vs first observed latency spike breach
- p50, p90, minimum, and average lead-time seconds by failure family
- false-alarm and missed-breach rates over observed outcomes
- confidence calibration, ECE, and Brier score
- top Mahalanobis attribution drivers
- estimated missed fills, spread loss, and opportunity cost

This makes the claim testable: the system should emit `EARLY_WARNING` while latency and throughput are still viable, quantify how early the warning arrived, and show which micro-signals drove the warning before the breach.

Current dashboard semantics:

| State | Meaning |
|---|---|
| `EARLY_WARNING` | Warning order occurs before the first modeled breach. Lead orders and lead time are meaningful. |
| `MISSED_BREACH` | A breach occurred before the warning. Lead orders/time are `0`, and the UI should not present this as a successful forecast. |
| `WATCH` | Warning exists but no later breach has been observed yet; lead time is pending. |
| `NO_SIGNAL` | No degradation evidence is available for the run. |

Economic impact is only computed from a defensible lead-order basis. If the engine did not produce an early warning or the run has no lead-order basis, missed fills, spread loss, opportunity cost, adverse selection, spread capture loss, and risk-curve dollars remain zero. This avoids contradictory reports such as nonzero adverse-selection cost with zero missed fills and zero opportunity cost.

Replay benchmark artifacts can be generated after running the scenario suite:

```bash
python3 scripts/degradation_benchmark.py --db latency.db --out-dir .
```

The benchmark compares Flash Crash, Liquidity Vacuum, Quote Stuffing, Opening Auction Burst, and Risk Breach Drill runs, then writes `degradation_benchmark.csv` and `degradation_benchmark.md`.

The Degradation tab also reconstructs an incident timeline, assigns an actionable class such as `QUEUE_CONGESTION`, `MARKET_STRESS`, or `RISK_LAYER_SATURATION`, estimates short-horizon breach probability, projects economic risk, and suggests intervention options with expected p99/throughput impact.

Evidence reports can be generated from the same run database:

```bash
python3 scripts/degradation_evidence_report.py --db latency.db --out-dir .
```

Run the full failure-injection population and generate the artifact set:

```bash
REPEATS=8 ORDERS=80000 ./scripts/run_degradation_evidence_suite.sh evidence_latency.db artifacts/degradation
```

For the next convergence tier, run 64 repeats, which produces 448 failure-injection runs:

```bash
REPEATS=64 ORDERS=80000 ./scripts/run_degradation_evidence_suite.sh evidence_latency_448.db artifacts/degradation_448
```

For a research-grade population, run 172 repeats, which produces 1,204 failure-injection runs:

```bash
REPEATS=172 ORDERS=80000 ./scripts/run_degradation_evidence_suite.sh evidence_latency_1200.db artifacts/degradation_1200
```

Or regenerate reports from an existing evidence database:

```bash
python3 scripts/degradation_benchmark.py --db evidence_latency.db --out-dir artifacts/degradation
python3 scripts/degradation_evidence_report.py --db evidence_latency.db --out-dir artifacts/degradation
```

Generate a convergence report across population tiers:

```bash
python3 scripts/population_stability_report.py \
  --population 56=evidence_latency.db \
  --population 112=evidence_latency_112.db \
  --population 224=evidence_latency_224.db \
  --out-dir artifacts/population_stability
```

Generate the Quote Stuffing case study:

```bash
python3 scripts/quote_stuffing_case_study.py \
  --db evidence_latency_112.db \
  --artifact-dir artifacts/degradation_112 \
  --out docs/QUOTE_STUFFING_CASE_STUDY.md
```

This writes:

- `degradation_benchmark.csv` / `.md`: scenario-level lead time, precision, recall, false alarm rate, missed breach rate, confidence, and risk.
- `intervention_accuracy.csv` / `.md`: predicted p99 after mitigation vs actual paired mitigation runs.
- `breach_forecast_accuracy.csv` / `.md`: expected breach time vs actual breach time and absolute error.
- `confidence_calibration.csv` / `.md`: confidence buckets, predicted breach probability, observed breach frequency, ECE contribution, and Brier score.
- `calibration_summary.csv` / `.md`: aggregate ECE and Brier score.
- `confidence_interval_summary.csv` / `.md`: bootstrap 95% confidence intervals for ECE, Brier score, overall lead time, and per-family lead time.
- `artifacts/population_stability/population_stability.csv` / `.md` / `.svg`: metric convergence across population sizes.
- `latency_cost_attribution.csv` / `.md`: p99 excess and estimated economic impact allocated across queue congestion, risk layer, allocator pressure, scheduler interference, and cancel pressure.
- `lead_time_quality.csv` / `.md`: p50, p90, and minimum observed lead time by failure family.
- `failure_family_leaderboard.csv` / `.md`: ranked failure families by average warning lead.
- `failure_injection_matrix.csv` / `.md`: failure type by lead time, precision, recall, false alarm rate, missed breach rate, risk, and recommended intervention.
- `failure_injection_lab.md`: reproducible command fragments for CPU starvation, scheduler migration, memory pressure, queue explosion, risk-layer slowdown, cancel storm, and market-data burst drills.
- `confidence_calibration.svg`, `forecast_error_distribution.svg`, `intervention_effectiveness.svg`, and `lead_time_histogram.svg`: visual evidence for reports and interview demos.

Counterfactual intervention ranking for a historical run:

```bash
python3 scripts/degradation_counterfactual_replayer.py --run-id 42 --db latency.db --out-dir .
```

This writes `counterfactual_42.csv`, `counterfactual_42.md`, and `counterfactual_42.svg`, ranking interventions by predicted p99, throughput, spike count, economic loss, and paired-run prediction error when a mitigation run exists.

### Real ITCH Replay

SoupBinTCP-framed NASDAQ ITCH captures can be streamed directly into the matching engine:

```bash
./build/bin/experiment_runner \
  --input-itch sample.itch \
  --itch-symbol YIN \
  --num-orders 100000 \
  --runs 3 \
  --warmups 1 \
  --config-name itch_yin_realdata \
  --db-path latency.db
```

For the included `sample.itch`, the busiest symbols found locally were `YIN`, `XON`, `WREI`, `XOMA`, and `WST`. Start with `YIN` for a dense replay slice.

Next evidence targets:

- 100, 200, 500, and 1,200-run failure-injection populations
- confidence intervals for ECE, Brier score, and lead-time percentiles
- polished case studies with screenshots, starting with Quote Stuffing: early warning, forecast, intervention, counterfactual replay, and actual outcome

Production-adjacent frontier:

- Real NIC and kernel telemetry: DPDK `rte_mbuf` ingestion, Linux `perf_event_open()` counters, eBPF probes, kernel scheduler traces, TCP drops, IRQ latency, and NUMA migration events correlated with degradation snapshots.
- Multi-machine deployment: separate matching, market-data, risk, and observer nodes with actual network degradation instead of only in-process synthetic failure injection.
- Additional exchange-style feeds: LOBSTER, TotalView, Coinbase L2, Binance depth, or similar order book feeds replayed through the matching engine to compare synthetic stressors against real market microstructure bursts.

## Tail Analysis Workflow

1. Start stack:

```bash
./scripts/start_stack.sh
```

2. In another terminal, stream run logs:

```bash
cd /mnt/c/Users/Hp/Desktop/project5fe/latency-forensics
tail -F logs/run_*.log
```

3. Launch a scenario from UI (`Simulator`).

4. Validate DB writes:

```bash
sqlite3 -cmd ".timeout 5000" latency.db "select run_id,config_name,mode,regime from runs order by run_id desc limit 5;"
sqlite3 -cmd ".timeout 5000" latency.db "select run_id,count(*) from spikes group by run_id order by run_id desc limit 10;"
sqlite3 -cmd ".timeout 5000" latency.db "select run_id,risk_orders_checked,risk_rejects,risk_fat_finger_rejects from runs order by run_id desc limit 10;"
```

## Repo Layout

```text
latency-forensics/
  ci/            # latency regression gate and distribution comparator
  chaos/         # trading chaos drills and recovery matrix
  ebpf/          # scheduler, IRQ, and TCP delay BPF probes
  engine/        # matching engine + core data structures
  engine/network # DPDK-compatible packet ingestion and packet-stage probes
  engine/perf    # perf_event_open counters and allocation tracker
  engine/recovery # market-data gap/replay recovery protocol
  engine/runtime # CPU pinning, thread affinity, NUMA allocation
  engine/time    # clock drift/PTP/TSC monitoring
  itch/          # ITCH parser and L3 book rebuilder
  gateway/       # order/risk gateway sequencing primitives
  replay/        # deterministic replay manifest helpers
  strategy/      # strategy sandbox and budget guard
  infra/         # experiment runner, classifiers, post-processing
  storage/       # SQLite schema + C++ DB wrapper
  api/           # FastAPI endpoints + SSE streams
  frontend/      # React + TypeScript dashboard
  scripts/       # bootstrap/start/stop/health/benchmark helpers
  docs/          # design + measurement docs + screenshots
```

---



### 1) Full System Overview

#### What this system does
It simulates exchange-like order flow, runs it through a low-latency C++ matching engine, captures per-order latency and spike signals, classifies spikes by likely cause, persists run artifacts in SQLite, and exposes everything through FastAPI + React for live analysis.

#### Why it exists
Most projects show median latency and stop there. Real trading infra fails in tails. This system exists to expose and explain p99/p99.9 behavior under stress and adversarial regimes, with reproducible runs and causal telemetry.

#### Who uses it
- Matching engine developers
- Performance/SRE engineers
- Risk/control engineers
- Quant platform teams validating execution infrastructure

#### Microstructure and matching engine basics
- **Market microstructure**: how orders interact in a limit order book, how liquidity forms, and how price moves through queue priority and sweeps.
- **Matching engine**: deterministic state machine that applies order events (add/cancel/match), enforces rules, and emits fills.

#### Why latency tails matter
- `p50` can look excellent while `p99/p99.9` is unusable.
- Tails determine worst-case execution cost, queue position loss, and risk of unstable behavior during volatility.

#### Latency forensics
Forensics means not just seeing spikes, but attributing them to mechanisms:
- queue backlog
- match-path complexity
- allocator pressure
- OS scheduling interference

#### Architecture
```mermaid
flowchart LR
  UI["React UI"] --> API["FastAPI"]
  API --> RUN["experiment_runner (C++)"]
  RUN --> ENG["matching_engine (C++)"]
  ENG --> DB["SQLite latency.db"]
  RUN --> LOG["logs/run_<id>.log"]
  API --> SSE["SSE metrics + console"]
  SSE --> UI
  API --> DB
```

#### Request flow
```mermaid
sequenceDiagram
  participant U as UI
  participant A as FastAPI
  participant R as experiment_runner
  participant D as SQLite
  U->>A: POST /runs (scenario config)
  A->>R: spawn process + args
  R->>D: insert run + metrics + spikes
  A-->>U: run_id + PID
  U->>A: GET /metrics/stream, /console/stream
  A-->>U: live telemetry + log tail
```

### 2) C++ Matching Engine Deep Dive

#### Core model
- Price-time priority FIFO
- Separate bid/ask ladders with per-level queues
- Cancels by id through cancel map
- L3 ITCH reconstruction before matching/risk simulation

#### Key data structures
- **OrderNode**: intrusive node for queue linkage
- **PriceLevel**: cache-line-aligned head/tail pointers + aggregate qty
- **NodePool**: preallocated memory pool, avoids malloc in hot path
- **CancelMap**: order-id lookup to remove orders quickly
- **RingBuffer**: bounded buffers for fills/telemetry
- **BookRebuilder L3 table**: preallocated open-addressed order state for ITCH modify/cancel/execute

#### Why these choices
- Linked queues simplify FIFO semantics and cancellation.
- Arrays for levels improve locality of top-level metadata.
- Pool allocator reduces allocator jitter and tail spikes.
- Preallocated L3 state avoids `std::unordered_map` allocation during packet replay.

#### CPU/perf concerns
- Pointer chasing hurts locality in deep sweeps.
- Branch-heavy code can mispredict under adversarial flow.
- False sharing avoided via careful struct layout/alignment.
- TSC timing (`rdtsc`/calibrated GHz) used for low-overhead timestamps.
- Linux hardware counters capture cycles, instructions, cache misses, branch misses, context switches, page faults, and CPU migrations where permissions allow.

#### Implemented optimizations (defense points)
1. **Bulk consume at level**
   Problem: per-lot loop overhead.
   Tradeoff: more complex fill accounting vs fewer branches.
2. **Deep-sweep path separation**
   Problem: long sweeps pollute common-case branch behavior.
   Tradeoff: more code paths but better predictable fast path.
3. **Toxic sweep defense mode**
   Problem: pathological multi-level traversal.
   Tradeoff: execution realism vs controlled stress behavior.
4. **Path tags + forensic ring**
   Problem: opaque tails.
   Tradeoff: slight probe overhead for explainability.

### 3) Performance Engineering

#### Methodology
- Warmups to stabilize caches/branch predictor
- Repeated measured runs, not single-shot claims
- Percentiles + variance + significance checks
- Separate packet-boundary stages so packet decode, ITCH parse, book update, risk, and response latency can be defended independently.
- Allocation proof: measured hot path must report zero calls to global `operator new` / `new[]`.

#### Why environment controls exist
- Turbo/frequency scaling introduces timing drift
- THP and scheduler behavior add long-tail jitter
- WSL + `/mnt/c` adds filesystem and locking variability

#### Environment score
The API exposes an explainable environment score. In Docker/WSL, the default score is `63/100`:

| Factor | Deduction |
|---|---:|
| CPU governor unavailable or not controllable | -15 |
| Turbo policy unavailable or not controlled | -10 |
| CPU isolation unavailable | -8 |
| IRQ routing unavailable | -4 |
| Scheduler noise observable but not separately penalized | -0 |

This is currently a fixed rubric in `api/environment.py`, not a runtime-tunable policy. Treat it as a developer-lab quality indicator, not a bare-metal certification result.

#### Statistics used
- Percentile ladder (`p50/p90/p99/p999/max`)
- Stability ratio
- SNR + Welch-style significance gate for A/B claims

### 4) Spike Forensics

#### Capture path
Probe stores sampled per-order timing segments and contextual fields (queue depth, bid/ask, pool remaining), then classifier assigns causal labels.

#### Classes and interpretation
- **QUEUE_BACKLOG**: queue wait dominates, depth elevated
- **MATCH_PATHOLOGY**: match phase dominates; sweep/fragmentation behavior
- **OS_INTERFERENCE**: long total with weak in-engine explanation
- **ALLOCATOR_STALL**: pool-near-empty pressure signature

Mitigation examples:
- backlog: ingress throttling / batching policy
- pathology: sweep-path optimization, level structure tuning
- OS: core isolation, governor/turbo controls
- allocator: larger pools, reclaim policy tuning

Spike table notes:

- The spike table is sortable by latency, order index, and classification.
- Order ID is used as the timestamp proxy because spike rows are captured on the matching path.
- Thread ID and CPU core are not stored in spike rows. The dashboard does not fabricate these values; use kernel/perf/eBPF evidence for scheduler or core-specific attribution.
- Spike classifications are mutually exclusive. Precedence is allocator pressure, OS interference, queue backlog, match pathology, then deterministic fallback.

Microstructure notes:

- Spread is a book-derived value when `best_bid` and `best_ask` are present on spike rows.
- Spread fallback is explicitly labeled as a latency-derived proxy.
- OFI is explicitly labeled as a latency-derived proxy because order side is not persisted in spike rows.

### 5) Risk Layer

#### Controls
- max order size
- fat-finger price deviation
- max notional
- STP flag
- price collar
- kill switch
- auction-halt heuristic

#### Why optional
Benchmark mode should measure pure engine behavior; venue/chaos modes include risk realism and overhead.

#### Telemetry fields (persisted per run)
- `risk_orders_checked`
- `risk_rejects`
- `risk_fat_finger_rejects`
- `risk_kill_rejects`
- `risk_notional_rejects`
- `risk_stp_rejects`
- `risk_collar_rejects`
- `risk_auction_halts`

### 6) Backend + Frontend Integrity

#### FastAPI responsibilities
- Run launch and lifecycle
- Metrics/spike/risk queries
- SSE for live metrics and live console
- Kernel evidence capture/correlation where host evidence is exposed

#### Frontend responsibilities
- Evidence run synchronization across tabs
- Live run display without switching forensic panels to incomplete runs
- Simulator presets
- Risk panel, spike timeline, microstructure, kernel evidence, A/B compare

#### Credibility lesson
If UI run context drifts from backend run context, charts become misleading. This project explicitly treats observability integrity as a first-class requirement: live monitoring and forensic evidence have separate run IDs when needed.

### A/B Comparison Rules

The comparison tab is intentionally conservative:

- Single aggregate rows are marked approximate.
- `LIKELY_SIGNIFICANT` means a visible difference pending repeated native runs, not publication-grade proof.
- The verdict explains p99 delta, throughput delta, spike-count delta, reject-rate movement, and root-cause class distribution.
- Large changes are reported with ratios, e.g. `31.0x Run A` or `75.0x reduction`.
- Kernel evidence is not silently merged into quick comparison; use the Kernel Evidence tab for scheduler, IRQ, and page-fault attribution.

### 7) DevOps / Deployment

#### Script roles
- `bootstrap.sh`: dependencies, build, DB init
- `start_stack.sh`: API + frontend startup, health waits
- `stop_stack.sh`: cleanup and port release
- `healthcheck.sh`: stack sanity
- `benchmark.sh`: repeatable scenario bench entrypoint
- `run_packet_boundary_benchmark.sh`: release-build packet boundary artifact generator
- `run_latency_regression_gate.sh`: packet benchmark plus CI latency regression report.
- `run_chaos_matrix.sh`: trading chaos matrix artifact generator.
- `capture_benchmark_machine.sh`: CPU/kernel/governor/NUMA/compiler evidence capture.
- `generate_flamegraphs.sh`: perf record + FlameGraph hot-path SVG pipeline.
- `run_hft_certification_suite.sh`: full packet, regression, replay, recovery, chaos, machine, flamegraph, and report suite.
- `generate_system_certification_report.py`: final certification report generator.
- `stress_validate.py`: concurrent and sequential run-launch validator for run IDs, metrics persistence, timeout behavior, and SQLite lock symptoms.
- `soak_validate.py`: long-duration reliability validator for health, completion latency, metrics persistence, DB growth, Docker resource growth, and lock symptoms.
- `ci_validate.sh` / `ci_validate.ps1`: CI-style stack validation covering build, Docker startup, stress validation, and browser regression.
- `wait_for_stack.py`: Linux CI helper for backend/frontend readiness polling.

#### WSL notes
- Linux FS path preferred (`~/projects/...`) for performance stability.
- Cross-filesystem (`/mnt/c`) works but increases jitter/locking risk.
- Packet-boundary artifacts intended for comparison should be generated on isolated Linux hardware, not from WSL filesystem paths.


- Built C++ low-latency matching engine platform with live tail-latency forensics and explainable spike attribution.


- Added scenario-driven stress harness (flash crash, opening burst, toxic sweep) with reproducible run registry and A/B significance gating.


- Shipped full observability stack (FastAPI + SSE + React) with synchronized run context, risk telemetry, and live engine console.


- SQLite chosen for local reproducibility and low operational overhead; not a distributed storage claim.
- WSL deployment optimized for developer velocity; bare-metal Linux remains target for serious latency claims.

### 11) File-by-File Walkthrough (major files)

- `engine/matching_engine.h`: hot path, probe integration, optional risk checks.
- `engine/core/order_book.h`: price-level queues, matching/cancel mechanics.
- `engine/core/node_pool.h`: fixed-capacity allocator for deterministic latency.
- `engine/network/MarketDataGateway.hpp`: zero-copy packet boundary path from `rte_mbuf` through book/risk response.
- `engine/perf/HardwareCounter.hpp`: Linux hardware/software counter sampling.
- `engine/perf/AllocationTracker.hpp`: measured-path heap allocation proof.
- `engine/runtime/CpuPinning.hpp`: isolated-core execution helper.
- `engine/runtime/NumaAllocator.hpp`: NUMA-aware allocation interface.
- `engine/time/ClockMonitor.hpp`: clock drift/PTP uncertainty monitor.
- `engine/recovery/MarketDataRecoveryEngine.hpp`: market-data sequence-gap recovery.
- `engine/degradation/TailRootCauseClassifier.hpp`: tail root-cause classifier.
- `itch/ITCHParser.hpp`: binary ITCH message parser.
- `itch/BookRebuilder.hpp`: L3 order book reconstruction with preallocated order-state table.
- `gateway/OrderGateway.hpp`: sequence/ack handling and duplicate/gap detection.
- `replay/ReplayManifest.hpp`: deterministic replay manifest JSON.
- `replay/ReplayCertificationEngine.hpp`: repeated-run determinism certification.
- `strategy/StrategySandbox.hpp`: strategy isolation and budget enforcement.
- `ci/LatencyRegressionChecker.cpp`: CI latency gate executable.
- `ci/baseline_latency.json`: committed latency baseline thresholds.
- `ebpf/*.bpf.c`: kernel-side scheduler, IRQ, and TCP delay probes.
- `infra/experiment_runner.cpp`: warmups, measured runs, classification, DB persistence.
- `infra/spike_classifier.h`: causal rule mapping for spikes.
- `storage/schema.sql`: runs/metrics/spikes/regime_events schema.
- `storage/db.cpp`: SQLite wrapper and inserts/queries.
- `api/routers/runs.py`: process launch + run creation.
- `api/routers/metrics.py`: metric retrieval + SSE streams.
- `api/routers/spikes.py`: spike list and class breakdown.
- `api/routers/risk.py`: risk config + telemetry endpoint.
- `api/routers/degradation.py`: measured/derived degradation evaluation, causal timeline, impact model, and intervention suggestions.
- `api/routers/kernel.py`: PSI/procfs/sysfs kernel evidence capture and market-kernel correlation.
- `api/routers/compare.py`: conservative A/B comparison with approximate single-row statistical gating.
- `frontend/src/App.tsx`: navigation + selected evidence run synchronization.
- `frontend/src/styles.css`: responsive dashboard layout rules used by browser/mobile regression tests.
- `frontend/playwright.config.ts`: browser regression configuration with desktop/mobile default projects and opt-in full browser matrix.
- `frontend/tests/e2e/dashboard.spec.ts`: Playwright checks for tabs, evidence pinning, chart rendering, mobile overflow, console errors, and UI-update timing.
- `frontend/src/components/LiveDashboard.tsx`: live run monitoring with explicit evidence-run pinning.
- `frontend/src/components/DegradationPanel.tsx`: measured-vs-derived degradation evidence, root causes, causal timeline, and impact view.
- `frontend/src/components/KernelEvidencePanel.tsx`: kernel evidence source quality and numeric kernel-latency correlation.
- `frontend/src/components/RiskPanel.tsx`: risk config, reject counters, per-run timeline, and class breakdown.
- `frontend/src/components/SpikeTimeline.tsx`: spike scatter, legend, sortable spike table, and tail-event detail.
- `frontend/src/components/RunComparison.tsx`: p50/p90/p99/p999 comparison, operational deltas, and explainable verdict.
- `frontend/src/components/*`: dashboards and analysis views.
- `scripts/*.sh`: bootstrap/start/stop/health/benchmark.
- `tests/performance/packet_boundary_bench.cpp`: 10M-message packet boundary benchmark and `artifacts/perf` writer.
- `tests/performance/market_replay_scale_bench.cpp`: parser-scale replay check; defaults to 100M messages but reduced runs are used for Docker/WSL shakedowns.
- `tests/correctness/recovery_protocol_test.cpp`: sequence-gap recovery correctness check.

### 12) Know more

1. **Why does tail latency diverge while median remains flat?**
   Because medians track common-case path length, while tails capture rare pathologies: deep sweeps, allocator edge states, cache misses, scheduler preemption, and lock/IO interference. Tail mitigation requires targeting rare slow paths, not average-path tuning.

2. **How can we detect scheduler preemption in-process?**
   Correlate sudden total-latency jumps with weak queue/match components, sample per-thread CPU time vs wall time deltas, and compare on isolated core vs shared core runs. A spike dominated by wall-time without matching internal work is OS interference candidate.

3. **When does pointer-rich FIFO become worse than array-compaction?**
   Under long sweeps and poor locality, linked structures incur pointer-chasing/cache misses and branch unpredictability. Array/SoA layouts can win when bounded compaction cost is lower than repeated cache-miss penalties.

4. **What invalidates TSC-based measurements?**
   Non-invariant TSC, unsynchronized cores, frequency scaling artifacts, VM/hypervisor timing anomalies, and cross-core migration without stable calibration assumptions.

5. **How can we  redesign for NUMA sockets?**
   Pin engine and memory to one NUMA node, shard books by symbol/partition with node-local allocators, avoid remote-memory ownership, and merge only at asynchronous boundaries.

6. **How can we prove risk checks are not silently bypassed?**
   Verify command-line risk flags in run logs, persist per-run risk counters, assert `risk_orders_checked > 0` for risk-enabled runs, and run adversarial configs guaranteed to trigger rejects (e.g., very low max order size/fat-finger threshold).

7. **How can we distinguish backlog vs match pathology statistically?**
   Compare component distributions: backlog has elevated queue-wait tails and depth correlation; pathology has elevated match-phase tails with sweep/depth traversal signatures. Use per-class conditional percentiles and regime-controlled repeats.

8. **What makes an A/B benchmark result untrustworthy?**
   No warmup control, single-run claims, mixed environment quality, unpinned cores, unstable governor/turbo state, and absent significance gating (effect size smaller than observed noise).

9. **Which observability bug can fake performance improvements?**
   Run-context mismatch (UI showing one run ID while metrics/spikes come from another), stale polling/SSE streams, or filtering that silently drops adverse samples.

10. **What breaks first at 10x flow?**
    Typically memory pools, cancel-map pressure, queue-depth explosion, and tail amplification from branch/cache collapse. Secondary failures include telemetry backpressure and persistence bottlenecks.

#### Glossary
- **FIFO priority**: first order at a price fills first.
- **Sweep**: order consumes multiple price levels.
- **Tail latency**: high-percentile response delays.
- **Forensics**: causal analysis of tails/spikes.
- **SSE**: one-way server push over HTTP.
- **THP**: Transparent Huge Pages; can affect latency behavior.
- **SNR**: signal-to-noise ratio for effect size vs variance.
