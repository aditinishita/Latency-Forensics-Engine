import subprocess
import os
from pathlib import Path
from fastapi import APIRouter, HTTPException
from api.db import get_db
from api.models import RunConfig, RunOut

router = APIRouter()

BASE_DIR = Path(__file__).resolve().parent.parent.parent
default_bin = str(BASE_DIR / "build" / "bin" / "experiment_runner")

# Path to the experiment_runner binary
BINARY = os.getenv("ENGINE_BIN", default_bin)


@router.post("/runs", summary="Start a new experiment run")
def start_run(cfg: RunConfig):
    """Launch experiment_runner as a subprocess and return immediately."""
    cmd = [
        BINARY,
        "--seed",         str(cfg.seed),
        "--num-orders",   str(cfg.num_orders),
        "--cancel-ratio", str(cfg.cancel_ratio),
        "--price-stddev", str(cfg.price_stddev),
        "--config-name",  cfg.config_name,
        "--core-id",      str(cfg.core_id),
    ]
    try:
        proc = subprocess.Popen(cmd)
        return {"status": "running", "pid": proc.pid}
    except FileNotFoundError:
        raise HTTPException(
            status_code=500,
            detail=f"Engine binary not found at '{BINARY}'. "
                   "Build the project first with scripts/build_release.sh."
        )


@router.get("/runs/{run_id}", response_model=RunOut, summary="Get run record by ID")
def get_run(run_id: int):
    row = get_db().execute(
        "SELECT * FROM runs WHERE run_id=?", (run_id,)
    ).fetchone()
    if not row:
        raise HTTPException(status_code=404, detail="Run not found")
    d = dict(row)
    # rename 'class' column if present to avoid Python keyword clash
    if "class" in d:
        d["spike_class"] = d.pop("class")
    return RunOut(**d)


@router.get("/runs", summary="List all runs")
def list_runs(limit: int = 50, offset: int = 0):
    rows = get_db().execute(
        "SELECT * FROM runs ORDER BY run_id DESC LIMIT ? OFFSET ?",
        (limit, offset)
    ).fetchall()
    return [dict(r) for r in rows]
