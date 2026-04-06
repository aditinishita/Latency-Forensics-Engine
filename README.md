# Latency Forensics Engine

A single-machine, deterministic, instrumented limit order book engine that measures,
records, and causally explains nanosecond-level latency behaviour under controlled
synthetic workloads.

## Quick Start (WSL / Ubuntu)

```bash
# 1. Prerequisites
sudo apt update
sudo apt install g++ cmake libsqlite3-dev libssl-dev python3 python3-pip python3-venv nodejs npm numactl

# 2. Optional: set up controlled environment (requires root)
sudo bash scripts/env_setup.sh
bash scripts/validate_env.sh   # should print env_quality=CONTROLLED

# 3. Build the C++ Engine
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j$(nproc)

# 4. Run correctness tests (all must exit 0)
./tests/correctness/book_invariants
./tests/correctness/cancel_map_test
./tests/correctness/replay_exact
cd ..

# 5. Run an experiment (generates latency.db)
numactl --cpunodebind=0 --membind=0 \
  ./build/bin/experiment_runner \
  --seed 42 --num-orders 2000000 \
  --cancel-ratio 0.2 --config-name baseline

# 6. Start the API server (Open a new terminal in the project root)
python3 -m venv api/venv
source api/venv/bin/activate
pip install -r api/requirements.txt
export PYTHONPATH="$(pwd)"
python3 -m uvicorn api.main:app --host 0.0.0.0 --port 8000

# 7. Start the frontend (Open a third terminal)
cd frontend && npm install && npm run dev
# Open http://localhost:3000
```

## Architecture

| Layer | Language | Purpose |
|-------|----------|---------|
| `engine/` | C++17 | Hot-path matching loop. Zero heap alloc, zero syscalls. |
| `infra/` | C++17 | Cold-path analysis: percentiles, spike classification, A/B stats. |
| `storage/` | C++17 + SQLite | WAL-mode database for all results. |
| `api/` | Python / FastAPI | Read-only REST server. |
| `frontend/` | React + TypeScript + Recharts | 5-screen diagnostic dashboard. |

## Performance Targets (bare-metal, isolated core)

| Metric | Target |
|--------|--------|
| Throughput | 1.5–2.5M orders/sec |
| p50 latency | 200–800 ns |
| p99 latency | 2–8 µs |
| p999 latency | 15–50 µs |
| Instrumentation overhead | < 20% |

## Key Design Properties

- **Determinism**: SHA-256 of fill log is identical across runs with the same seed.
- **Zero-overhead baseline**: `MatchingEngine<NullProbe>` eliminates all timing calls under -O3.
- **Causal attribution**: 4 priority-ordered rules classify each spike into OS_INTERFERENCE,
  QUEUE_BACKLOG, MATCH_PATHOLOGY, ALLOCATOR_STALL, or UNKNOWN.
- **A/B statistical gating**: SNR > 2.0 AND Welch p < 0.01 required before claiming significance.

## Repository Structure

```
latency-forensics/
├── engine/core/      # timing.h, order.h, order_book.h, cancel_map.h, node_pool.h, ...
├── engine/           # matching_engine.h/.cpp, order_generator.h
├── infra/            # experiment_runner, post_processor, spike_classifier, binary_log, ...
├── storage/          # schema.sql, db.h/.cpp
├── api/              # FastAPI REST server
├── frontend/         # React dashboard
├── tests/correctness # book_invariants, cancel_map_test, replay_exact
├── tests/performance # throughput_bench, latency_bench
├── scripts/          # env_setup.sh, validate_env.sh, build_release.sh, run_experiment.sh
└── docs/             # DESIGN.md, MEASUREMENT.md
```

## Verification Checklist

Before reporting any latency result:

- [ ] `validate_env.sh` exits 0 and prints `env_quality=CONTROLLED`
- [ ] `check_invariant_tsc()` returns true
- [ ] All three correctness tests pass (exit 0)
- [ ] `fill_sha256` identical across all 7 measurement runs (same seed)
- [ ] `overhead_pct` < 0.20 in metrics table
- [ ] `stability_ratio` < 1.15 for all measurement runs
- [ ] For A/B: SNR > 2.0 AND Welch p-value < 0.01
