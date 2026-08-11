
"""Long-duration reliability validator for the latency forensics stack.

The stress validator focuses on launch concurrency. This soak validator focuses
on gradual degradation: missing metrics, stale health, growing DB/resource use,
and SQLite lock symptoms across many sequential runs.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import sqlite3
import subprocess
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


def request_json(method: str, url: str, payload: dict[str, Any] | None = None, timeout: float = 30) -> Any:
    data = None if payload is None else json.dumps(payload).encode("utf-8")
    req = urllib.request.Request(
        url,
        data=data,
        method=method,
        headers={"Content-Type": "application/json"},
    )
    with urllib.request.urlopen(req, timeout=timeout) as res:
        body = res.read().decode("utf-8")
        if not body:
            return {}
        return json.loads(body)


def request_status(url: str, timeout: float = 5) -> tuple[bool, str | None]:
    try:
        with urllib.request.urlopen(url, timeout=timeout) as res:
            return 200 <= res.status < 500, None
    except Exception as exc:
        return False, str(exc)


def launch(base_url: str, prefix: str, index: int, orders: int) -> dict[str, Any]:
    payload = {
        "seed": 90_000 + index,
        "num_orders": orders,
        "cancel_ratio": 0.15,
        "price_stddev": 1.0,
        "config_name": f"{prefix}_{index:05d}",
        "core_id": 0,
        "regime": "normal",
        "sweep_policy": "normal",
        "mode": "standard",
        "risk_enabled": False,
        "runs": 1,
        "warmups": 0,
        "inject_failure": "none",
    }
    started = time.time()
    try:
        out = request_json("POST", f"{base_url}/runs", payload)
        out["index"] = index
        out["config_name"] = payload["config_name"]
        out["launch_ms"] = round((time.time() - started) * 1000, 2)
        return out
    except Exception as exc:
        return {
            "index": index,
            "config_name": payload["config_name"],
            "error": str(exc),
            "launch_ms": round((time.time() - started) * 1000, 2),
        }


def list_runs(base_url: str, limit: int = 100) -> list[dict[str, Any]]:
    rows = request_json("GET", f"{base_url}/runs?limit={limit}")
    return rows if isinstance(rows, list) else rows.get("value", rows)


def wait_for_run(base_url: str, config_name: str, timeout_s: float) -> tuple[dict[str, Any] | None, float]:
    started = time.time()
    deadline = started + timeout_s
    while time.time() < deadline:
        rows = list_runs(base_url, 100)
        for row in rows:
            if row.get("config_name") == config_name and row.get("status") == "complete":
                return row, round(time.time() - started, 3)
        time.sleep(0.5)
    return None, round(time.time() - started, 3)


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
        try:
            if path.stat().st_mtime < since - 2:
                continue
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
        return {
            "db_bytes": db_path.stat().st_size,
            "runs": conn.execute("SELECT COUNT(*) FROM runs").fetchone()[0],
            "metrics": conn.execute("SELECT COUNT(*) FROM metrics").fetchone()[0],
            "spikes": conn.execute("SELECT COUNT(*) FROM spikes").fetchone()[0],
            "duplicate_run_ids": [
                row[0]
                for row in conn.execute("SELECT run_id FROM runs GROUP BY run_id HAVING COUNT(*) > 1").fetchall()
            ],
        }
    finally:
        conn.close()


MEM_RE = re.compile(r"^\s*([0-9.]+)\s*([KMGT]?i?B)\s*$", re.IGNORECASE)


def bytes_from_docker_value(value: str) -> float | None:
    match = MEM_RE.match(value.strip())
    if not match:
        return None
    number = float(match.group(1))
    unit = match.group(2).lower()
    scale = {
        "b": 1,
        "kb": 1_000,
        "mb": 1_000_000,
        "gb": 1_000_000_000,
        "tb": 1_000_000_000_000,
        "kib": 1024,
        "mib": 1024**2,
        "gib": 1024**3,
        "tib": 1024**4,
    }.get(unit)
    return None if scale is None else number * scale


def docker_stats(containers: list[str]) -> dict[str, Any]:
    if not containers:
        return {}
    try:
        proc = subprocess.run(
            ["docker", "stats", "--no-stream", "--format", "{{json .}}", *containers],
            check=False,
            capture_output=True,
            text=True,
            timeout=20,
        )
    except Exception as exc:
        return {"available": False, "error": str(exc)}
    if proc.returncode != 0:
        return {"available": False, "error": proc.stderr.strip() or proc.stdout.strip()}

    rows: list[dict[str, Any]] = []
    for line in proc.stdout.splitlines():
        try:
            row = json.loads(line)
        except json.JSONDecodeError:
            continue
        mem_usage = str(row.get("MemUsage", ""))
        mem_current = mem_usage.split("/")[0].strip() if "/" in mem_usage else mem_usage
        row["MemCurrentBytes"] = bytes_from_docker_value(mem_current)
        row["CPUPctFloat"] = float(str(row.get("CPUPerc", "0")).replace("%", "") or 0)
        rows.append(row)
    return {"available": True, "rows": rows}


def run_soak(args: argparse.Namespace) -> dict[str, Any]:
    base_url = args.base_url.rstrip("/")
    started = time.time()
    prefix = f"soak_{int(started)}"
    health_url = args.health_url or base_url.replace("/api/v1", "/health")

    db_before = db_stats(args.db_path)
    docker_before = docker_stats(args.docker_containers)
    samples: list[dict[str, Any]] = []
    health_failures: list[dict[str, Any]] = []

    for index in range(1, args.runs + 1):
        health_ok, health_error = request_status(health_url)
        if not health_ok:
            health_failures.append({"index": index, "phase": "before_launch", "error": health_error})

        launch_response = launch(base_url, prefix, index, args.orders)
        completed_row = None
        complete_seconds = None
        metric_ok = False
        metric_error = None

        if not launch_response.get("error"):
            completed_row, complete_seconds = wait_for_run(base_url, launch_response["config_name"], args.run_timeout_seconds)
            if completed_row and completed_row.get("run_id") is not None:
                metric_ok, metric_error = has_metrics(base_url, int(completed_row["run_id"]))

        health_after_ok, health_after_error = request_status(health_url)
        if not health_after_ok:
            health_failures.append({"index": index, "phase": "after_complete", "error": health_after_error})

        sample = {
            "index": index,
            "config_name": launch_response.get("config_name"),
            "launch_id": launch_response.get("launch_id"),
            "launch_ms": launch_response.get("launch_ms"),
            "launch_error": launch_response.get("error"),
            "run_id": completed_row.get("run_id") if completed_row else None,
            "complete_seconds": complete_seconds,
            "metrics_ok": metric_ok,
            "metrics_error": metric_error,
            "db": db_stats(args.db_path),
            "docker": docker_stats(args.docker_containers),
        }
        samples.append(sample)
        if args.progress:
            print(json.dumps(sample, sort_keys=True), flush=True)
        time.sleep(args.delay_ms / 1000.0)

    db_after = db_stats(args.db_path)
    docker_after = docker_stats(args.docker_containers)
    lock_hits = scan_logs(args.log_dir, started)
    completed = [sample for sample in samples if sample.get("run_id")]
    missing_metrics = [sample for sample in samples if sample.get("run_id") and not sample.get("metrics_ok")]
    launch_errors = [sample for sample in samples if sample.get("launch_error")]
    timed_out = [sample for sample in samples if not sample.get("run_id") and not sample.get("launch_error")]

    db_growth_bytes = None
    if db_before.get("db_bytes") is not None and db_after.get("db_bytes") is not None:
        db_growth_bytes = db_after["db_bytes"] - db_before["db_bytes"]

    memory_growth = []
    before_by_name = {
        row.get("Name") or row.get("Container"): row
        for row in docker_before.get("rows", [])
        if isinstance(row, dict)
    }
    for row in docker_after.get("rows", []):
        name = row.get("Name") or row.get("Container")
        before = before_by_name.get(name, {})
        if before.get("MemCurrentBytes") is not None and row.get("MemCurrentBytes") is not None:
            memory_growth.append({
                "container": name,
                "growth_bytes": row["MemCurrentBytes"] - before["MemCurrentBytes"],
            })

    result = {
        "requested": {
            "runs": args.runs,
            "orders": args.orders,
            "delay_ms": args.delay_ms,
            "run_timeout_seconds": args.run_timeout_seconds,
        },
        "summary": {
            "completed_runs": len(completed),
            "launch_errors": len(launch_errors),
            "timeouts": len(timed_out),
            "missing_metrics": len(missing_metrics),
            "health_failures": len(health_failures),
            "lock_hits": len(lock_hits),
            "db_growth_bytes": db_growth_bytes,
            "memory_growth": memory_growth,
        },
        "health_failures": health_failures,
        "launch_errors": launch_errors,
        "timeouts": timed_out,
        "missing_metrics": missing_metrics,
        "logs": {"lock_hits": lock_hits},
        "database_before": db_before,
        "database_after": db_after,
        "docker_before": docker_before,
        "docker_after": docker_after,
        "samples": samples,
    }

    max_db_growth = args.max_db_growth_mb * 1024 * 1024
    max_mem_growth = args.max_memory_growth_mb * 1024 * 1024
    memory_failures = [
        row for row in memory_growth
        if row.get("growth_bytes") is not None and row["growth_bytes"] > max_mem_growth
    ]
    failed = bool(
        launch_errors
        or timed_out
        or missing_metrics
        or health_failures
        or lock_hits
        or (db_growth_bytes is not None and db_growth_bytes > max_db_growth)
        or memory_failures
        or db_after.get("duplicate_run_ids")
    )
    result["thresholds"] = {
        "max_db_growth_mb": args.max_db_growth_mb,
        "max_memory_growth_mb": args.max_memory_growth_mb,
        "memory_failures": memory_failures,
    }
    result["passed"] = not failed
    return result


def main() -> int:
    parser = argparse.ArgumentParser(description="Run long-duration stack soak validation.")
    parser.add_argument("--base-url", default="http://localhost:8000/api/v1")
    parser.add_argument("--health-url", default=None)
    parser.add_argument("--runs", type=int, default=100)
    parser.add_argument("--orders", type=int, default=1000)
    parser.add_argument("--delay-ms", type=int, default=250)
    parser.add_argument("--run-timeout-seconds", type=float, default=60)
    parser.add_argument("--max-db-growth-mb", type=float, default=512)
    parser.add_argument("--max-memory-growth-mb", type=float, default=512)
    parser.add_argument("--db-path", type=Path, default=Path(os.environ.get("DB_PATH", "latency.db")))
    parser.add_argument("--log-dir", type=Path, default=Path("logs"))
    parser.add_argument("--docker-containers", nargs="*", default=[])
    parser.add_argument("--output", type=Path, default=Path("artifacts/reliability/soak_latest.json"))
    parser.add_argument("--progress", action="store_true")
    args = parser.parse_args()

    result = run_soak(args)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, indent=2, sort_keys=True), encoding="utf-8")
    print(json.dumps(result, indent=2, sort_keys=True))
    return 0 if result["passed"] else 1


if __name__ == "__main__":
    sys.exit(main())
