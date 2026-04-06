import subprocess
import os
from fastapi import APIRouter, HTTPException
from api.db import get_db

router = APIRouter()

BINARY = os.getenv("ENGINE_BIN", "../build/bin/experiment_runner")


@router.post("/runs/{run_id}/replay",
             summary="Replay a prior run and verify fill determinism")
def replay_run(run_id: int):
    """
    Trigger ReplayEngine on the source run's binary order log.
    Returns: { replay_run_id, fill_match }
    fill_match=true means SHA-256 of fills is identical — engine is deterministic.
    """
    db = get_db()
    row = db.execute(
        "SELECT fill_sha256, num_orders, cancel_ratio FROM runs WHERE run_id=?",
        (run_id,)
    ).fetchone()

    if not row:
        raise HTTPException(status_code=404, detail="Source run not found")

    expected_sha = row["fill_sha256"] or ""
    num_orders   = row["num_orders"]

    # Launch engine in replay mode
    cmd = [
        BINARY,
        "--replay-run",  str(run_id),
        "--num-orders",  str(num_orders),
    ]
    try:
        result = subprocess.run(cmd, capture_output=True, text=True, timeout=300)
    except FileNotFoundError:
        raise HTTPException(
            status_code=500,
            detail=f"Engine binary not found: {BINARY}"
        )
    except subprocess.TimeoutExpired:
        raise HTTPException(status_code=504, detail="Replay timed out")

    # Parse fill_match from stdout: "fill_match=true" or "fill_match=false"
    fill_match = "fill_match=true" in result.stdout

    # Latest run_id in DB is the replay run
    latest = db.execute(
        "SELECT run_id FROM runs ORDER BY run_id DESC LIMIT 1"
    ).fetchone()
    replay_run_id = latest["run_id"] if latest else None

    return {
        "source_run_id":  run_id,
        "replay_run_id":  replay_run_id,
        "fill_match":     fill_match,
        "expected_sha256": expected_sha,
    }
