# Run and Verify

## Prerequisites

- CMake 3.20 or newer
- C++17 compiler
- SQLite development library
- OpenSSL development library
- Python 3.11 or newer
- Node.js 20 or newer

## Local Run

Open a terminal in the project directory:

```bash
cd /home/shiv/Downloads/Telegram\ Desktop/project5fe/latency-forensics
```

Build the native engine:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
```

Run the correctness checks:

```bash
./build/tests/correctness/book_invariants
./build/tests/correctness/cancel_map_test
./build/tests/correctness/replay_exact
./build/tests/correctness/journal_round_trip
./build/tests/correctness/recovery_protocol_test
```

Every command should exit with status `0` and report `PASS`.

Create and activate a Python virtual environment for the API:

```bash
python3 -m venv .api-venv
. .api-venv/bin/activate
pip install -r api/requirements.txt
```

Start the API in the first terminal:

```bash
cd api
uvicorn main:app --host 0.0.0.0 --port 8000
```

Install frontend dependencies and start Vite in a second terminal:

```bash
cd /home/shiv/Downloads/Telegram\ Desktop/project5fe/latency-forensics/frontend
npm install
VITE_API_BASE=http://localhost:8000/api/v1 npm run dev -- --host 0.0.0.0 --port 5173
```

Open `http://localhost:5173` in a browser.

## Verify the Running Stack

Run these commands in a third terminal:

```bash
curl http://localhost:8000/health
curl 'http://localhost:8000/api/v1/runs?limit=3'
curl http://localhost:8000/api/v1/risk/telemetry
```

The health response must be:

```json
{"status":"ok"}
```

Build the frontend production bundle:

```bash
cd frontend
npm run build
```

Run the full native validation again after changes:

```bash
cd ..
cmake --build build -j"$(nproc)"
./build/tests/correctness/book_invariants
./build/tests/correctness/cancel_map_test
./build/tests/correctness/replay_exact
./build/tests/correctness/journal_round_trip
./build/tests/correctness/recovery_protocol_test
git diff --check
```

## Docker Run

Build and start both services:

```bash
docker compose up --build -d
```

Verify service status and endpoints:

```bash
docker compose ps
curl http://localhost:8000/health
curl 'http://localhost:8000/api/v1/runs?limit=3'
```

Open `http://localhost:5173` after the containers are healthy.

Stop the stack when finished:

```bash
docker compose down
```

## Common Problems

- If CMake cannot find OpenSSL or SQLite, install the system development packages and configure again.
- If CMake reports that `CMakeCache.txt` was created in a different directory, rename the old `build` directory and run the build commands again.
- If Vite reports a missing Rollup optional dependency, run `npm install` inside `frontend` and retry.
- If the API cannot find the engine, build it first and set `ENGINE_BIN` to the absolute path of `build/bin/experiment_runner`.
- If port `8000` or `5173` is occupied, stop the existing service or select another port and update `VITE_API_BASE`.
