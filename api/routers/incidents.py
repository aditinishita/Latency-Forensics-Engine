"""Incident Time Machine endpoints."""

from fastapi import APIRouter, HTTPException
from db import get_db
import math

router = APIRouter()


STATE_FIELDS = [
    "best_bid", "best_ask", "spread_ticks",
    "bid_top_volume", "ask_top_volume", "bid_top_orders", "ask_top_orders",
    "node_pool_remaining", "risk_rejects", "risk_orders_checked", "risk_auction_halts",
    "queue_pressure", "queue_entropy", "heartbeat_wobble_ns", "system_lag",
    "mahalanobis_d2", "health_score", "prediction_regime", "horizon_seconds",
]


def _frame(row):
    d = dict(row)
    d["features"] = [d.get(f"f{i}", 0.0) or 0.0 for i in range(8)]
    d["attribution"] = [d.get(f"a{i}", 0.0) or 0.0 for i in range(8)]
    return d


def _delta(current, historical):
    out = {}
    for field in STATE_FIELDS:
        c = current.get(field, 0) or 0
        h = historical.get(field, 0) or 0
        out[field] = c - h
    out["features"] = [
        (current.get(f"f{i}", 0.0) or 0.0) - (historical.get(f"f{i}", 0.0) or 0.0)
        for i in range(8)
    ]
    out["attribution"] = [
        (current.get(f"a{i}", 0.0) or 0.0) - (historical.get(f"a{i}", 0.0) or 0.0)
        for i in range(8)
    ]
    return out


def _vector(frame):
    values = [
        frame.get("queue_pressure", 0.0) or 0.0,
        frame.get("queue_entropy", 0.0) or 0.0,
        frame.get("heartbeat_wobble_ns", 0.0) or 0.0,
        frame.get("system_lag", 0.0) or 0.0,
        frame.get("mahalanobis_d2", 0.0) or 0.0,
        100.0 - (frame.get("health_score", 100.0) or 100.0),
        frame.get("spread_ticks", 0.0) or 0.0,
        frame.get("risk_rejects", 0.0) or 0.0,
    ]
    values.extend(frame.get(f"f{i}", 0.0) or 0.0 for i in range(8))
    values.extend((frame.get(f"a{i}", 0.0) or 0.0) * 100.0 for i in range(8))
    return values


def _cosine_similarity(a, b):
    dot = sum(x * y for x, y in zip(a, b))
    na = math.sqrt(sum(x * x for x in a))
    nb = math.sqrt(sum(y * y for y in b))
    if na <= 1e-12 or nb <= 1e-12:
        return 0.0
    return dot / (na * nb)


def _mitigation_success_rate(db, run_id: int, incident_id: int) -> float:
    frame = db.execute(
        """
        SELECT prediction_regime FROM incident_frames
        WHERE run_id=? AND incident_id=?
        ORDER BY order_index DESC
        LIMIT 1
        """,
        (run_id, incident_id),
    ).fetchone()
    if not frame:
        return 0.0
    regime = dict(frame).get("prediction_regime", 0) or 0
    resolved = db.execute(
        """
        SELECT COUNT(*) AS n FROM incident_frames
        WHERE run_id=? AND incident_id=? AND health_score>=80 AND prediction_regime=0
        """,
        (run_id, incident_id),
    ).fetchone()
    if regime == 0:
        return 1.0
    return 1.0 if (dict(resolved).get("n", 0) or 0) > 0 else 0.0


@router.get("/incidents/{run_id}", summary="List replayable degradation incidents for a run")
def list_incidents(run_id: int):
    db = get_db()
    run = db.execute("SELECT run_id FROM runs WHERE run_id=?", (run_id,)).fetchone()
    if not run:
        raise HTTPException(status_code=404, detail="Run not found")

    rows = db.execute(
        """
        SELECT incident_id,
               MIN(order_index) AS start_order,
               MAX(order_index) AS end_order,
               COUNT(*) AS frame_count,
               MIN(health_score) AS min_health,
               MAX(mahalanobis_d2) AS max_mahalanobis_d2,
               MAX(prediction_regime) AS final_regime
        FROM incident_frames
        WHERE run_id=?
        GROUP BY incident_id
        ORDER BY start_order ASC
        """,
        (run_id,),
    ).fetchall()
    return [dict(r) for r in rows]


@router.get("/incidents/{run_id}/{incident_id}/replay", summary="Replay incident frames")
def replay_incident(run_id: int, incident_id: int, speed: float = 1.0, limit: int = 200):
    db = get_db()
    rows = db.execute(
        """
        SELECT * FROM incident_frames
        WHERE run_id=? AND incident_id=?
        ORDER BY order_index ASC
        LIMIT ?
        """,
        (run_id, incident_id, limit),
    ).fetchall()
    if not rows:
        raise HTTPException(status_code=404, detail="Incident not found")

    frames = [_frame(r) for r in rows]
    base_ts = frames[0]["timestamp_ns"] or 0
    safe_speed = speed if speed > 0 else 1.0
    for frame in frames:
        frame["replay_offset_ms"] = ((frame["timestamp_ns"] or 0) - base_ts) / 1_000_000.0 / safe_speed

    return {
        "run_id": run_id,
        "incident_id": incident_id,
        "speed": safe_speed,
        "frame_count": len(frames),
        "frames": frames,
    }


@router.get("/incidents/{run_id}/{incident_id}/compare", summary="Compare historical incident state to current run state")
def compare_incident(run_id: int, incident_id: int):
    db = get_db()
    historical_row = db.execute(
        """
        SELECT * FROM incident_frames
        WHERE run_id=? AND incident_id=?
        ORDER BY order_index ASC
        LIMIT 1
        """,
        (run_id, incident_id),
    ).fetchone()
    current_row = db.execute(
        """
        SELECT * FROM incident_frames
        WHERE run_id=?
        ORDER BY order_index DESC
        LIMIT 1
        """,
        (run_id,),
    ).fetchone()
    if not historical_row or not current_row:
        raise HTTPException(status_code=404, detail="Incident not found")

    historical = dict(historical_row)
    current = dict(current_row)
    return {
        "run_id": run_id,
        "incident_id": incident_id,
        "historical_state": _frame(historical),
        "current_state": _frame(current),
        "delta": _delta(current, historical),
    }


@router.get("/incidents/{run_id}/{incident_id}/similar", summary="Find similar historical degradation incidents")
def similar_incidents(run_id: int, incident_id: int, limit: int = 5):
    db = get_db()
    target_row = db.execute(
        """
        SELECT * FROM incident_frames
        WHERE run_id=? AND incident_id=?
        ORDER BY order_index ASC
        LIMIT 1
        """,
        (run_id, incident_id),
    ).fetchone()
    if not target_row:
        raise HTTPException(status_code=404, detail="Incident not found")

    target = dict(target_row)
    target_vec = _vector(target)
    candidates = db.execute(
        """
        SELECT f.*
        FROM incident_frames f
        JOIN (
            SELECT run_id, incident_id, MIN(order_index) AS first_order
            FROM incident_frames
            WHERE NOT (run_id=? AND incident_id=?)
            GROUP BY run_id, incident_id
        ) firsts
          ON firsts.run_id=f.run_id
         AND firsts.incident_id=f.incident_id
         AND firsts.first_order=f.order_index
        """,
        (run_id, incident_id),
    ).fetchall()

    matches = []
    for cand_row in candidates:
        cand = dict(cand_row)
        sim = _cosine_similarity(target_vec, _vector(cand))
        matches.append({
            "run_id": cand["run_id"],
            "incident_id": cand["incident_id"],
            "order_index": cand["order_index"],
            "similarity_pct": round(sim * 100.0, 2),
            "health_score": cand.get("health_score", 100.0),
            "mahalanobis_d2": cand.get("mahalanobis_d2", 0.0),
            "prediction_regime": cand.get("prediction_regime", 0),
            "mitigation_success": _mitigation_success_rate(db, cand["run_id"], cand["incident_id"]),
        })

    matches.sort(key=lambda item: item["similarity_pct"], reverse=True)
    top = matches[:max(1, min(limit, 25))]
    success_rate = sum(item["mitigation_success"] for item in top) / len(top) if top else 0.0
    return {
        "run_id": run_id,
        "incident_id": incident_id,
        "matches": top,
        "previous_mitigation_success_rate_pct": round(success_rate * 100.0, 2),
    }
