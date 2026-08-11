
"""Operational stress validator for the latency forensics stack.

This intentionally uses only the Python standard library so it can run on a
host, in WSL, or inside the backend container.
"""

from __future__ import annotations

import argparse
import concurrent.futures
import json
import os
import sqlite3
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path
from typing import Any


LOCK_PATTERNS = (
    "database is locked",
    "SQLITE_BUSY",
    "SQLITE_LOCKED",
    "insert_run error",
)


def request_json(method: str, url: str, payload: dict[str, Any] | None = None) -> Any:
    data = None if payload is None else json.dumps(payload).encode("utf-8")
    req = urllib.request.Request(
        url,
        data=data,
        method=method,
        headers={"Content-Type": "application/json"},
    )
    with urllib.request.urlopen(req, timeout=30) as res:
        return json.loads(res.read().decode("utf-8"))


def launch(base_url: str, prefix: str, index: int, orders: int) -> dict[str, Any]:
    payload = {
        "seed": 50_000 + index,
        "num_orders": orders,
        "cancel_ratio": 0.15,
        "price_stddev": 1.0,
        "config_name": f"{prefix}_{index}",
        "core_id": 0,
        "regime": "normal",
        "sweep_policy": "normal",
        "mode": "standard",
        "risk_enabled": False,
        "runs": 1,
        "warmups": 0,
        "inject_failure": "none",
    }
    try:
        out = request_json("POST", f"{base_url}/runs", payload)
        out["index"] = index
        return out
    except Exception as exc:
        return {"index": index, "error": str(exc)}


def list_runs(base_url: str, limit: int) -> list[dict[str, Any]]:
    rows = request_json("GET", f"{base_url}/runs?limit={limit}")
    return rows if isinstance(rows, list) else rows.get("value", rows)


def has_metrics(base_url: str, run_id: int) -> tuple[bool, str | None]:
    try:
        request_json("GET", f"{base_url}/runs/{run_id}/metrics")
        return True, None
    except urllib.error.HTTPError as exc:
        return False, f"HTTP {exc.code}"
    except Exception as exc:
        return False, str(exc)


def scan_logs(log_dir: Path, since: float) -> list[str]:
    if not log_dir.exists():
        return []
    hits: list[str] = []
    for path in sorted(log_dir.glob("run*.log"), key=lambda p: p.stat().st_mtime, reverse=True):
        if path.stat().st_mtime < since - 2:
            continue
        try:
            text = path.read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
        for pattern in LOCK_PATTERNS:
            if pattern.lower() in text.lower():
                hits.append(f"{path.name}: {pattern}")
    return hits


def db_stats(db_path: Path | None) -> dict[str, Any]:
    if db_path is None or not db_path.exists():
        return {}
    conn = sqlite3.connect(str(db_path), timeout=30)
    try:
        runs = conn.execute("SELECT COUNT(*) FROM runs").fetchone()[0]
        metrics = conn.execute("SELECT COUNT(*) FROM metrics").fetchone()[0]
        duplicate_ids = conn.execute(
            "SELECT run_id FROM runs GROUP BY run_id HAVING COUNT(*) > 1"
        ).fetchall()
        return {
            "db_bytes": db_path.stat().st_size,
            "runs": runs,
            "metrics": metrics,
            "duplicate_run_ids": [row[0] for row in duplicate_ids],
        }
    finally:
        conn.close()


def run_validation(args: argparse.Namespace) -> dict[str, Any]:
    base_url = args.base_url.rstrip("/")
    started = time.time()
    before_db = db_stats(args.db_path)

    concurrent_prefix = f"stress_concurrent_{int(started)}"
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.concurrent) as pool:
        concurrent_responses = list(
            pool.map(
                lambda i: launch(base_url, concurrent_prefix, i, args.orders),
                range(1, args.concurrent + 1),
            )
        )

    sequential_prefix = f"stress_sequential_{int(started)}"
    sequential_responses = []
    for i in range(1, args.sequential + 1):
        sequential_responses.append(launch(base_url, sequential_prefix, i, args.orders))
        time.sleep(args.sequential_delay_ms / 1000.0)

    expected_count = args.concurrent + args.sequential
    rows: list[dict[str, Any]] = []
    stress_rows: list[dict[str, Any]] = []
    deadline = time.time() + args.settle_seconds
    while True:
        rows = list_runs(base_url, max(100, expected_count + 20))
        stress_rows = [
            row for row in rows
            if str(row.get("config_name", "")).startswith((concurrent_prefix, sequential_prefix))
        ]
        if len(stress_rows) >= expected_count or time.time() >= deadline:
            break
        time.sleep(1.0)
    run_ids = [int(row["run_id"]) for row in stress_rows if row.get("run_id") is not None]
    metrics = [{"run_id": rid, "ok": ok, "error": err} for rid in run_ids for ok, err in [has_metrics(base_url, rid)]]

    launch_ids = [
        response.get("launch_id")
        for response in [*concurrent_responses, *sequential_responses]
        if response.get("launch_id")
    ]
    duplicate_launch_ids = sorted({item for item in launch_ids if launch_ids.count(item) > 1})
    duplicate_run_ids = sorted({item for item in run_ids if run_ids.count(item) > 1})
    errors = [r for r in [*concurrent_responses, *sequential_responses] if r.get("error")]

    result = {
        "requested": {
            "concurrent": args.concurrent,
            "sequential": args.sequential,
            "orders": args.orders,
        },
        "responses": {
            "count": len(concurrent_responses) + len(sequential_responses),
            "errors": errors,
            "unique_launch_ids": len(set(launch_ids)),
            "duplicate_launch_ids": duplicate_launch_ids,
            "returned_run_ids": [
                r.get("run_id") for r in [*concurrent_responses, *sequential_responses]
                if r.get("run_id") is not None
            ],
        },
        "persistence": {
            "persisted_count": len(stress_rows),
            "run_ids": sorted(run_ids),
            "duplicate_run_ids": duplicate_run_ids,
            "missing_metrics": [row for row in metrics if not row["ok"]],
            "metrics_count": sum(1 for row in metrics if row["ok"]),
        },
        "logs": {
            "lock_hits": scan_logs(args.log_dir, started),
        },
        "database_before": before_db,
        "database_after": db_stats(args.db_path),
    }

    failed = bool(
        errors
        or duplicate_launch_ids
        or duplicate_run_ids
        or len(stress_rows) != expected_count
        or any(not row["ok"] for row in metrics)
        or result["logs"]["lock_hits"]
    )
    result["passed"] = not failed
    return result


def main() -> int:
    parser = argparse.ArgumentParser(description="Stress validate API-launched runs and SQLite persistence.")
    parser.add_argument("--base-url", default="http://localhost:8000/api/v1")
    parser.add_argument("--concurrent", type=int, default=10)
    parser.add_argument("--sequential", type=int, default=25)
    parser.add_argument("--orders", type=int, default=1500)
    parser.add_argument("--settle-seconds", type=float, default=8.0)
    parser.add_argument("--sequential-delay-ms", type=int, default=550)
    parser.add_argument("--db-path", type=Path, default=Path(os.environ.get("DB_PATH", "latency.db")))
    parser.add_argument("--log-dir", type=Path, default=Path("logs"))
    args = parser.parse_args()

    result = run_validation(args)
    print(json.dumps(result, indent=2, sort_keys=True))
    return 0 if result["passed"] else 1


if __name__ == "__main__":
    sys.exit(main())
