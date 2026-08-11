"""
regime.py — Market regime control endpoints.

GET  /api/v1/regime/current            → RegimeStatus
POST /api/v1/regime/set                → set active regime for next run
GET  /api/v1/regime/timeline/{run_id}  → list of regime change events from DB
GET  /api/v1/regime/info               → descriptions + params for all regimes
"""

from fastapi import APIRouter, HTTPException
from db import get_db
from models import RegimeStatus, RegimeEvent, REGIME_NAMES
from typing import List

router = APIRouter()


_current_regime: str = "normal"
_transition_count: int = 0


@router.get("/regime/current", response_model=RegimeStatus,
            summary="Get current active regime")
def get_regime():
    return RegimeStatus(
        current_regime=_current_regime,
        transition_count=_transition_count,
        available_regimes=REGIME_NAMES,
    )


@router.post("/regime/set", response_model=RegimeStatus,
             summary="Set the regime for the next experiment run")
def set_regime(regime: str):
    global _current_regime, _transition_count
    valid = [r for r in REGIME_NAMES if r not in ("mixed", "adversarial")]
    if regime not in REGIME_NAMES:
        raise HTTPException(
            status_code=400,
            detail=f"Unknown regime '{regime}'. Valid: {REGIME_NAMES}"
        )
    if regime != _current_regime:
        _transition_count += 1
    _current_regime = regime
    return RegimeStatus(
        current_regime=_current_regime,
        transition_count=_transition_count,
        available_regimes=REGIME_NAMES,
    )


@router.get("/regime/timeline/{run_id}",
            summary="Get regime change events recorded during a run")
def get_regime_timeline(run_id: int):
    db = get_db()

    run = db.execute("SELECT run_id, regime FROM runs WHERE run_id=?",
                     (run_id,)).fetchone()
    if not run:
        raise HTTPException(status_code=404, detail="Run not found")


    try:
        rows = db.execute(
            "SELECT seq, regime, ts FROM regime_events WHERE run_id=? ORDER BY seq",
            (run_id,)
        ).fetchall()
        if rows:
            return {"run_id": run_id, "events": [dict(r) for r in rows]}
    except Exception:
        pass


    regime = dict(run).get("regime", "normal") or "normal"
    return {
        "run_id": run_id,
        "events": [{"seq": 0, "regime": regime, "ts": 0}]
    }


@router.get("/regime/info", summary="Get description and parameters for all regimes")
def get_regime_info():
    return {
        "regimes": [
            {
                "name": "normal",
                "label": "Normal Market",
                "description": "Baseline Gaussian limit order flow. 20% cancel rate, standard qty.",
                "risk_level": "low",
                "cancel_ratio": 0.20,
                "aggressive_ratio": 0.10,
                "qty_scale": 1.0,
                "color": "#a6e3a1",
            },
            {
                "name": "flash_crash",
                "label": "Flash Crash",
                "description": "Aggressive sell-side tsunami. Large qty, strong negative price bias.",
                "risk_level": "critical",
                "cancel_ratio": 0.05,
                "aggressive_ratio": 0.75,
                "qty_scale": 8.0,
                "color": "#f38ba8",
            },
            {
                "name": "liquidity_drought",
                "label": "Liquidity Drought",
                "description": "82% cancel rate, sparse resting orders. Book depth collapses.",
                "risk_level": "high",
                "cancel_ratio": 0.82,
                "aggressive_ratio": 0.05,
                "qty_scale": 0.4,
                "color": "#fab387",
            },
            {
                "name": "quote_stuffing",
                "label": "Quote Stuffing",
                "description": "Rapid limit+cancel bursts (16 per slot). Designed to saturate matching.",
                "risk_level": "high",
                "cancel_ratio": 0.70,
                "aggressive_ratio": 0.02,
                "qty_scale": 0.5,
                "color": "#cba6f7",
            },
            {
                "name": "toxic_sweep",
                "label": "Toxic Sweep",
                "description": "Massive aggressive orders (20x qty). Sweeps 15+ levels per event.",
                "risk_level": "critical",
                "cancel_ratio": 0.02,
                "aggressive_ratio": 0.95,
                "qty_scale": 20.0,
                "color": "#f38ba8",
            },
            {
                "name": "cancel_storm",
                "label": "Cancel Storm",
                "description": "92% cancel ratio targeting recent order IDs. Stress-tests cancel map.",
                "risk_level": "high",
                "cancel_ratio": 0.92,
                "aggressive_ratio": 0.01,
                "qty_scale": 0.3,
                "color": "#fab387",
            },
            {
                "name": "opening_burst",
                "label": "Opening Auction Burst",
                "description": "Clustered prices near mid, 5x volume. Simulates market open.",
                "risk_level": "medium",
                "cancel_ratio": 0.08,
                "aggressive_ratio": 0.30,
                "qty_scale": 5.0,
                "color": "#89b4fa",
            },
            {
                "name": "mixed",
                "label": "Mixed (Markov)",
                "description": "Markov regime transitions. Switches regimes probabilistically.",
                "risk_level": "variable",
                "cancel_ratio": None,
                "aggressive_ratio": None,
                "qty_scale": None,
                "color": "#94e2d5",
            },
            {
                "name": "adversarial",
                "label": "Adversarial Max",
                "description": "All adversarial regimes at max intensity. Extreme stress test.",
                "risk_level": "critical",
                "cancel_ratio": None,
                "aggressive_ratio": None,
                "qty_scale": None,
                "color": "#f38ba8",
            },
        ]
    }
