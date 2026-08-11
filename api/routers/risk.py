"""
risk.py — Risk controls endpoints.

GET  /api/v1/risk/config       → current RiskConfig
POST /api/v1/risk/config       → update RiskConfig
GET  /api/v1/risk/telemetry    → live RiskTelemetry from last run
POST /api/v1/risk/kill         → arm kill switch (marks in state)
POST /api/v1/risk/reset        → disarm kill switch
GET  /api/v1/risk/history      → per-run risk reject counts
"""

from fastapi import APIRouter
from db import get_db
from models import RiskConfig, RiskTelemetry

router = APIRouter()


_risk_config = RiskConfig()
_kill_switch_armed: bool = False


_last_telemetry = RiskTelemetry()


def current_risk_config() -> RiskConfig:
    return _risk_config


@router.get("/risk/config", response_model=RiskConfig,
            summary="Get current risk configuration")
def get_risk_config():
    return _risk_config


@router.post("/risk/config", response_model=RiskConfig,
             summary="Update risk configuration (applied to next run)")
def update_risk_config(cfg: RiskConfig):
    global _risk_config
    _risk_config = cfg
    return _risk_config


@router.get("/risk/telemetry", response_model=RiskTelemetry,
            summary="Get live risk telemetry from most recent run")
def get_risk_telemetry():
    """
    Pulls risk reject counts from the most recent run in the DB.
    In a full deployment this would read from a shared memory segment.
    """
    db = get_db()
    try:


        row = db.execute(
            """SELECT risk_orders_checked, risk_rejects, risk_kill_rejects,
                      risk_fat_finger_rejects, risk_notional_rejects,
                      risk_stp_rejects, risk_collar_rejects, risk_auction_halts
               FROM runs
               WHERE mode IN ('venue', 'chaos')
                  OR COALESCE(risk_orders_checked, 0) > 0
                  OR COALESCE(risk_rejects, 0) > 0
               ORDER BY run_id DESC LIMIT 1"""
        ).fetchone()

        if not row:
            row = db.execute(
                """SELECT risk_orders_checked, risk_rejects, risk_kill_rejects,
                          risk_fat_finger_rejects, risk_notional_rejects,
                          risk_stp_rejects, risk_collar_rejects, risk_auction_halts
                   FROM runs
                   ORDER BY run_id DESC LIMIT 1"""
            ).fetchone()
        if row:
            _last_telemetry.orders_checked = row["risk_orders_checked"] or 0
            _last_telemetry.total_rejects = row["risk_rejects"] or 0
            _last_telemetry.kill_rejects = row["risk_kill_rejects"] or 0
            _last_telemetry.fat_finger_rejects = row["risk_fat_finger_rejects"] or 0
            _last_telemetry.notional_rejects = row["risk_notional_rejects"] or 0
            _last_telemetry.stp_rejects = row["risk_stp_rejects"] or 0
            _last_telemetry.collar_rejects = row["risk_collar_rejects"] or 0
            _last_telemetry.auction_halts = row["risk_auction_halts"] or 0
    except Exception:
        pass

    _last_telemetry.kill_switch_armed = _kill_switch_armed
    return _last_telemetry


@router.post("/risk/kill", summary="Arm the kill switch (rejects all orders until reset)")
def arm_kill_switch():
    global _kill_switch_armed
    _kill_switch_armed = True
    _last_telemetry.kill_switch_armed = True
    return {"kill_switch": "ARMED", "message": "All orders will be rejected until reset."}


@router.post("/risk/reset", summary="Disarm the kill switch")
def reset_kill_switch():
    global _kill_switch_armed
    _kill_switch_armed = False
    _last_telemetry.kill_switch_armed = False
    return {"kill_switch": "DISARMED", "message": "Engine accepting orders."}


@router.get("/risk/history", summary="Per-run risk reject counts for timeline chart")
def risk_history(limit: int = 30):
    """
    Returns risk reject counts per run for the reject-rate timeline chart.
    """
    db = get_db()
    try:
        rows = db.execute(
            """SELECT run_id, config_name, regime, risk_rejects, num_orders, created_at
               FROM runs
               WHERE risk_rejects IS NOT NULL
               ORDER BY run_id DESC LIMIT ?""",
            (limit,)
        ).fetchall()
        return [dict(r) for r in reversed(rows)]
    except Exception:

        return []
