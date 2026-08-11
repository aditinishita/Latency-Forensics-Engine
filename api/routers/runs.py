"""Run management endpoints."""

import os
import subprocess
import time
import uuid
from functools import lru_cache
from pathlib import Path
from fastapi import APIRouter, HTTPException
from db import get_db
from environment import effective_env_quality, environment_explanation, environment_score
from models import RunConfig, RunOut
from .risk import current_risk_config
from paths import project_root

router = APIRouter()

BASE_DIR = project_root()
default_bin = str(BASE_DIR / "build" / "bin" / "experiment_runner")
BINARY = os.getenv("ENGINE_BIN", default_bin)
LOG_DIR = BASE_DIR / "logs"


@lru_cache(maxsize=1)
def _engine_help() -> str:
    try:
        result = subprocess.run(
            [BINARY, "--help"],
            capture_output=True,
            text=True,
            timeout=5,
        )
    except Exception:
        return ""
    return f"{result.stdout}\n{result.stderr}"


@router.post("/runs", summary="Start a new experiment run")
def start_run(cfg: RunConfig):
    """Launch experiment_runner as a subprocess and return immediately."""
    binary_path = Path(BINARY)
    if not binary_path.exists():
        raise HTTPException(
            status_code=500,
            detail=f"Engine binary not found at '{BINARY}'. Run ./scripts/bootstrap.sh first."
        )
    if not os.access(binary_path, os.X_OK):
        raise HTTPException(
            status_code=500,
            detail=f"Engine binary is not executable at '{BINARY}'. In WSL run: chmod +x {BINARY}"
        )

    cmd = [
        BINARY,
        "--seed",          str(cfg.seed),
        "--num-orders",    str(cfg.num_orders),
        "--cancel-ratio",  str(cfg.cancel_ratio),
        "--price-stddev",  str(cfg.price_stddev),
        "--config-name",   cfg.config_name,
        "--core-id",       str(cfg.core_id),
        "--regime",        cfg.regime,
        "--sweep-policy",  cfg.sweep_policy,
        "--mode",          cfg.mode,
        "--runs",          str(cfg.runs),
        "--warmups",       str(cfg.warmups),
    ]

    if cfg.inject_failure and cfg.inject_failure != "none":
        if "--inject-failure" not in _engine_help():
            raise HTTPException(
                status_code=400,
                detail="This engine binary does not support failure injection. Rebuild the engine with inject-failure support or choose 'none'.",
            )
        cmd += ["--inject-failure", cfg.inject_failure]


    if cfg.risk_enabled or cfg.mode in ("venue", "chaos"):
        cmd.append("--risk-enabled")
        rcfg = current_risk_config()
        cmd += [
            "--max-order-size", str(rcfg.max_order_size),
            "--fat-finger-pct", str(rcfg.fat_finger_pct),
            "--max-notional", str(rcfg.max_notional),
            "--collar-ticks", str(rcfg.collar_ticks),
            "--auction-window", str(rcfg.auction_window),
            "--auction-lvl-thresh", str(rcfg.auction_lvl_thresh),
        ]
        if rcfg.stp_enabled:
            cmd.append("--stp-enabled")

    LOG_DIR.mkdir(exist_ok=True)
    launch_id = f"{int(time.time() * 1000)}_{uuid.uuid4().hex[:8]}"
    log_path = LOG_DIR / f"run_launch_{launch_id}.log"

    try:
        with open(log_path, "ab", buffering=0) as log_file:
            log_file.write(
                (
                    f"starting run...\n"
                    f"launch_id={launch_id}\n"
                    f"run_id=pending until native runner commits SQLite row\n"
                    f"seed={cfg.seed} regime={cfg.regime}\n"
                    f"cpu_affinity=REQUESTED core={cfg.core_id}\n"
                    f"cpu_isolation=NO in API launcher preflight; native runner prints definitive validation below\n"
                    f"freq_governor=unknown until native environment validation\n"
                    f"orders={cfg.num_orders} runs={cfg.runs} warmups={cfg.warmups}\n"
                ).encode("utf-8")
            )
        log_file = open(log_path, "ab", buffering=0)
        try:
            proc = subprocess.Popen(
                cmd,
                cwd=str(BASE_DIR),
                stdout=log_file,
                stderr=subprocess.STDOUT,
                close_fds=True,
            )
            log_file = None
        finally:
            if log_file is not None:
                log_file.close()
        return {
            "status": "running",
            "pid": proc.pid,
            "cmd": " ".join(cmd),
            "run_id": None,
            "launch_id": launch_id,
            "log_file": log_path.name,
        }
    except FileNotFoundError:
        raise HTTPException(
            status_code=500,
            detail=f"Engine binary not found at '{BINARY}'. Run ./scripts/bootstrap.sh first."
        )
    except OSError as exc:
        raise HTTPException(
            status_code=500,
            detail=f"Failed to launch engine: {exc}. Log path: {log_path}"
        )


@router.get("/runs/{run_id}", response_model=RunOut, summary="Get run record by ID")
def get_run(run_id: int):
    row = get_db().execute(
        "SELECT * FROM runs WHERE run_id=?", (run_id,)
    ).fetchone()
    if not row:
        raise HTTPException(status_code=404, detail="Run not found")
    d = dict(row)
    d["env_quality"] = effective_env_quality(d.get("env_quality"))
    d["env_score"] = environment_score(d.get("env_quality"))
    d["env_explanation"] = environment_explanation(d.get("env_quality"))
    if "class" in d:
        d["spike_class"] = d.pop("class")
    return RunOut(**d)


@router.get("/runs", summary="List all runs")
def list_runs(limit: int = 50, offset: int = 0):
    rows = get_db().execute(
        "SELECT * FROM runs ORDER BY run_id DESC LIMIT ? OFFSET ?",
        (limit, offset)
    ).fetchall()
    out = []
    for row in rows:
        d = dict(row)
        d["env_quality"] = effective_env_quality(d.get("env_quality"))
        d["env_score"] = environment_score(d.get("env_quality"))
        d["env_explanation"] = environment_explanation(d.get("env_quality"))
        out.append(d)
    return out


@router.delete("/runs/{run_id}", summary="Delete a run and all associated data")
def delete_run(run_id: int):
    db = get_db()
    row = db.execute("SELECT run_id FROM runs WHERE run_id=?", (run_id,)).fetchone()
    if not row:
        raise HTTPException(status_code=404, detail="Run not found")
    db.execute("DELETE FROM metrics WHERE run_id=?", (run_id,))
    db.execute("DELETE FROM spikes   WHERE run_id=?", (run_id,))
    try:
        db.execute("DELETE FROM regime_events WHERE run_id=?", (run_id,))
    except Exception:
        pass
    db.execute("DELETE FROM runs WHERE run_id=?", (run_id,))
    db.connection.commit()
    return {"deleted": run_id}
