"""
replay.py — Event journal replay control endpoints.

POST /api/v1/runs/{run_id}/replay     → trigger full deterministic replay (existing)
GET  /api/v1/replay/status            → current replay state
POST /api/v1/replay/load/{run_id}     → load a run's journal for step replay
POST /api/v1/replay/seek/{event_n}    → seek to event N
POST /api/v1/replay/step              → step one event forward
POST /api/v1/replay/play              → start continuous playback
POST /api/v1/replay/pause             → pause playback
"""

import subprocess
import os
import time
from fastapi import APIRouter, HTTPException
from db import get_db
from models import ReplayStatus
from paths import project_root

router = APIRouter()

BASE_DIR = project_root()
default_bin = str(BASE_DIR / "build" / "bin" / "experiment_runner")
BINARY = os.getenv("ENGINE_BIN", default_bin)


_replay_state = ReplayStatus()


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

    cmd = [
        BINARY,
        "--replay-run",  str(run_id),
        "--num-orders",  str(num_orders),
    ]
    try:
        result = subprocess.run(cmd, capture_output=True, text=True, timeout=300)
    except FileNotFoundError:
        raise HTTPException(status_code=500, detail=f"Engine binary not found: {BINARY}")
    except subprocess.TimeoutExpired:
        raise HTTPException(status_code=504, detail="Replay timed out")

    fill_match = "fill_match=true" in result.stdout
    latest = db.execute(
        "SELECT run_id FROM runs ORDER BY run_id DESC LIMIT 1"
    ).fetchone()
    replay_run_id = latest["run_id"] if latest else None


    _replay_state.loaded_run_id = run_id
    _replay_state.total_events  = num_orders
    _replay_state.current_event = num_orders
    _replay_state.is_playing    = False

    return {
        "source_run_id":   run_id,
        "replay_run_id":   replay_run_id,
        "fill_match":      fill_match,
        "expected_sha256": expected_sha,
    }


@router.get("/replay/status", response_model=ReplayStatus,
            summary="Get current replay state")
def get_replay_status():
    return _replay_state


@router.post("/replay/load/{run_id}", response_model=ReplayStatus,
             summary="Load a run's journal for step-by-step replay")
def load_replay(run_id: int):
    db = get_db()
    row = db.execute(
        "SELECT num_orders FROM runs WHERE run_id=?", (run_id,)
    ).fetchone()
    if not row:
        raise HTTPException(status_code=404, detail="Run not found")

    _replay_state.loaded_run_id = run_id
    _replay_state.total_events  = row["num_orders"]
    _replay_state.current_event = 0
    _replay_state.is_playing    = False
    return _replay_state


@router.post("/replay/seek/{event_n}", response_model=ReplayStatus,
             summary="Seek to event N in the loaded journal")
def seek_replay(event_n: int):
    if _replay_state.loaded_run_id is None:
        raise HTTPException(status_code=400, detail="No journal loaded. Call /replay/load/{run_id} first.")
    if event_n < 0 or event_n > _replay_state.total_events:
        raise HTTPException(
            status_code=400,
            detail=f"Event {event_n} out of range [0, {_replay_state.total_events}]"
        )
    _replay_state.current_event = event_n
    _replay_state.is_playing    = False
    return _replay_state


@router.post("/replay/step", response_model=ReplayStatus,
             summary="Step one event forward in the loaded journal")
def step_replay():
    if _replay_state.loaded_run_id is None:
        raise HTTPException(status_code=400, detail="No journal loaded.")
    if _replay_state.current_event < _replay_state.total_events:
        _replay_state.current_event += 1
    _replay_state.is_playing = False
    return _replay_state


@router.post("/replay/play", response_model=ReplayStatus,
             summary="Start continuous replay playback")
def play_replay(speed: float = 1.0):
    if _replay_state.loaded_run_id is None:
        raise HTTPException(status_code=400, detail="No journal loaded.")
    _replay_state.is_playing = True
    _replay_state.speed      = speed
    return _replay_state


@router.post("/replay/pause", response_model=ReplayStatus,
             summary="Pause replay playback")
def pause_replay():
    _replay_state.is_playing = False
    return _replay_state
