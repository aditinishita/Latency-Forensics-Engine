"""Latency metrics, live metrics SSE, and engine console SSE endpoints."""

import asyncio
import json
import time
from pathlib import Path

from fastapi import APIRouter, HTTPException
from fastapi.responses import StreamingResponse

from db import get_db
from environment import effective_env_quality
from models import LiveMetrics, MetricOut
from paths import project_root

router = APIRouter()
BASE_DIR = project_root()
LOG_DIR = BASE_DIR / "logs"


@router.get("/runs/{run_id}/metrics", response_model=MetricOut, summary="Get latency metrics for a run")
def get_metrics(run_id: int):
    row = get_db().execute(
        "SELECT * FROM metrics WHERE run_id=?", (run_id,)
    ).fetchone()
    if not row:
        raise HTTPException(status_code=404, detail="Metrics not found for this run")
    return MetricOut(**dict(row))


@router.get("/metrics/history", summary="Last N metric rows for sparkline history")
def metrics_history(limit: int = 30):
    rows = get_db().execute(
        """
        SELECT m.*, r.regime, r.status, r.config_name
        FROM metrics m
        JOIN runs r ON r.run_id = m.run_id
        ORDER BY m.run_id DESC
        LIMIT ?
        """,
        (limit,),
    ).fetchall()
    return [dict(r) for r in reversed(rows)]


async def _live_metrics_generator():
    db = get_db()

    while True:
        try:
            run_row = db.execute(
                "SELECT * FROM runs ORDER BY run_id DESC LIMIT 1"
            ).fetchone()

            if run_row:
                run = dict(run_row)
                run_id = run["run_id"]
                metric_row = db.execute(
                    "SELECT * FROM metrics WHERE run_id=? ORDER BY metric_id DESC LIMIT 1",
                    (run_id,),
                ).fetchone()

                if metric_row:
                    m = dict(metric_row)
                    payload = LiveMetrics(
                        run_id=run_id,
                        p50_ns=m.get("p50_ns"),
                        p99_ns=m.get("p99_ns"),
                        p999_ns=m.get("p999_ns"),
                        max_ns=m.get("max_ns"),
                        throughput=m.get("throughput"),
                        regime=run.get("regime", "normal"),
                        risk_rejects=run.get("risk_rejects"),
                        env_quality=effective_env_quality(run.get("env_quality")),
                        status=run.get("status", "idle"),
                        ts=time.time(),
                    )
                else:
                    payload = LiveMetrics(
                        run_id=run_id,
                        regime=run.get("regime", "normal"),
                        env_quality=effective_env_quality(run.get("env_quality")),
                        status=run.get("status", "idle"),
                        ts=time.time(),
                    )
            else:
                payload = LiveMetrics(status="idle", ts=time.time())

            yield f"data: {payload.model_dump_json()}\n\n"

        except Exception as e:
            error_payload = json.dumps({"error": str(e), "ts": time.time()})
            yield f"data: {error_payload}\n\n"

        await asyncio.sleep(0.5)


def _newest_engine_log() -> Path | None:
    if not LOG_DIR.exists():
        return None
    candidates = sorted(
        LOG_DIR.glob("run_*.log"),
        key=lambda p: p.stat().st_mtime,
        reverse=True,
    )
    return candidates[0] if candidates else None


async def _console_generator():
    last_file: Path | None = None
    position = 0

    while True:
        try:
            current = _newest_engine_log()
            if current is None:
                yield "data: waiting for engine log...\n\n"
                await asyncio.sleep(0.75)
                continue

            if current != last_file:
                last_file = current
                position = 0
                yield f"data: attached {current.name}\n\n"

            size = current.stat().st_size
            if size < position:
                position = 0

            if size > position:
                with open(current, "r", encoding="utf-8", errors="replace") as f:
                    f.seek(position)
                    chunk = f.read()
                    position = f.tell()

                for line in chunk.splitlines():
                    yield f"data: {line}\n\n"

        except Exception as e:
            yield f"data: console stream error: {str(e)}\n\n"

        await asyncio.sleep(0.5)


@router.get("/metrics/stream", summary="SSE stream of live metrics at 2Hz")
async def metrics_stream():
    return StreamingResponse(
        _live_metrics_generator(),
        media_type="text/event-stream",
        headers={
            "Cache-Control": "no-cache",
            "X-Accel-Buffering": "no",
            "Connection": "keep-alive",
        },
    )


@router.get("/console/stream", summary="SSE stream of the latest engine log")
async def console_stream():
    return StreamingResponse(
        _console_generator(),
        media_type="text/event-stream",
        headers={
            "Cache-Control": "no-cache",
            "X-Accel-Buffering": "no",
            "Connection": "keep-alive",
        },
    )
