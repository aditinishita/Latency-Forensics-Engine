"""
degradation.py — Predictive Market Infrastructure Degradation Engine endpoints.

GET  /api/v1/degradation/timeline/{run_id}    → degradation score snapshots over time
GET  /api/v1/degradation/events/{run_id}       → regime transition events
GET  /api/v1/degradation/heatmap/{run_id}      → feature correlation heatmap matrix
GET  /api/v1/degradation/score/{run_id}        → latest health score / regime for a run
GET  /api/v1/degradation/postmortem/{run_id}   → postmortem analysis block
GET  /api/v1/degradation/evaluation/{run_id}   → lead-time / precision-style predictor evidence
"""

from fastapi import APIRouter, HTTPException
from db import get_db
from typing import List, Optional
from pydantic import BaseModel

router = APIRouter()

REGIME_LABELS = {
    0: "HEALTHY",
    1: "DEGRADED",
    2: "CONGESTED",
    3: "JITTER_UNSTABLE",
    4: "RISK_BACKPRESSURE",
    5: "STREAMING_LAG",
    6: "PRE_FAILURE",
}

FEATURE_NAMES = [
    "ack_latency", "fill_variance", "cancel_skew", "sweep_depth",
    "queue_entropy", "heartbeat_wobble", "queue_pressure", "system_lag",
]


def _normalize(vals: List[float]) -> List[float]:
    total = sum(max(0.0, v) for v in vals)
    if total <= 1e-12:
        return [0.0 for _ in vals]
    return [max(0.0, v) / total for v in vals]


def _regime_from_health(health: float, d2: float) -> int:
    if health < 25 or d2 > 18:
        return 6
    if health < 50 or d2 > 10:
        return 2
    if health < 80 or d2 > 5:
        return 1
    return 0


def _derived_snapshots(db, run_id: int, limit: int = 500) -> List[dict]:
    metric = db.execute("SELECT * FROM metrics WHERE run_id=?", (run_id,)).fetchone()
    if not metric:
        return []
    m = dict(metric)
    p99 = float(m.get("p99_ns") or 0.0)
    p999 = float(m.get("p999_ns") or p99 or 1.0)
    throughput = float(m.get("throughput") or 250000.0)
    scale = max(1.0, p999 - max(1.0, p99))

    rows = db.execute(
        """SELECT * FROM spikes
           WHERE run_id=?
           ORDER BY order_id ASC
           LIMIT ?""",
        (run_id, limit),
    ).fetchall()
    if not rows:
        return []

    out: List[dict] = []
    for idx, row in enumerate(rows):
        sp = dict(row)
        total = float(sp.get("total_ns") or 0.0)
        queue = float(sp.get("queue_wait_ns") or 0.0)
        match = float(sp.get("match_ns") or 0.0)
        spread = abs(float(sp.get("best_ask") or 0.0) - float(sp.get("best_bid") or 0.0))
        depth = float(sp.get("queue_depth") or 0.0)
        pool = float(sp.get("pool_remain") or 0.0)
        cls = sp.get("spike_class") or "UNKNOWN"

        latency_pressure = max(0.0, (total - p99) / scale)
        queue_pressure = queue / max(total, 1.0)
        match_pressure = match / max(total, 1.0)
        allocator_pressure = 1.0 if cls == "ALLOCATOR_STALL" or pool < 1024 else 0.0
        os_pressure = 1.0 if cls == "OS_INTERFERENCE" else 0.0
        book_pressure = 1.0 if cls == "MATCH_PATHOLOGY" else match_pressure
        entropy = min(1.0, depth / 1000.0)
        spread_pressure = min(1.0, spread / 100.0)

        features = [
            total,
            max(0.0, total - p99),
            queue,
            match,
            entropy,
            os_pressure,
            queue_pressure,
            max(os_pressure, allocator_pressure, spread_pressure),
        ]
        attribution = _normalize([
            latency_pressure,
            max(0.0, total - p99) / max(total, 1.0),
            queue_pressure * 0.8,
            book_pressure,
            entropy * 0.5,
            os_pressure,
            queue_pressure,
            max(os_pressure, allocator_pressure, spread_pressure),
        ])
        d2 = round(1.0 + latency_pressure * 8.0 + os_pressure * 5.0 + queue_pressure * 4.0 + book_pressure * 3.0, 3)
        health = round(max(1.0, 100.0 - min(95.0, d2 * 4.2)), 2)
        regime = _regime_from_health(health, d2)
        snap = {
            "snapshot_id": idx + 1,
            "run_id": run_id,
            "order_index": int(sp.get("order_id") or 0),
            "mahalanobis_d2": d2,
            "health_score": health,
            "regime": regime,
            "horizon_seconds": round(max(0.001, (100.0 - health) / 100.0 * 10.0), 4),
            "derived": True,
        }
        for i, val in enumerate(features):
            snap[f"f{i}"] = val
        for i, val in enumerate(attribution):
            snap[f"a{i}"] = val
        out.append(snap)
    return out


def _snapshot_out(run_id: int, d: dict):
    features = [d.get(f"f{i}", 0.0) or 0.0 for i in range(8)]
    attribution = [d.get(f"a{i}", 0.0) or 0.0 for i in range(8)]
    regime = d.get("regime", 0) or 0
    label = REGIME_LABELS.get(regime, "UNKNOWN")
    if d.get("derived") and regime != 0:
        label = f"DERIVED_{label}"
    return DegradationSnapshot(
        snapshot_id=d.get("snapshot_id", 0),
        run_id=run_id,
        order_index=d.get("order_index", 0),
        mahalanobis_d2=d.get("mahalanobis_d2", 0.0) or 0.0,
        health_score=d.get("health_score", 100.0) or 100.0,
        regime=regime,
        regime_label=label,
        horizon_seconds=d.get("horizon_seconds", 180.0) or 180.0,
        features=features,
        attribution=attribution,
    )


class DegradationSnapshot(BaseModel):
    snapshot_id: int
    run_id: int
    order_index: int
    mahalanobis_d2: float
    health_score: float
    regime: int
    regime_label: str
    horizon_seconds: float
    features: List[float]
    attribution: List[float]


class DegradationEventOut(BaseModel):
    event_id: int
    run_id: int
    order_index: int
    timestamp_ns: int
    old_regime: int
    old_regime_label: str
    new_regime: int
    new_regime_label: str
    mahalanobis_d2: float
    health_score: float
    description: Optional[str] = None


class LatestDegradationScore(BaseModel):
    run_id: int
    health_score: float
    mahalanobis_d2: float
    regime: int
    regime_label: str
    horizon_seconds: float
    severity: str


class RootCauseOut(BaseModel):
    feature: str
    attribution_pct: float
    current_value: float


class EconomicImpactOut(BaseModel):
    estimated_missed_fills: int
    estimated_spread_loss_usd: float
    estimated_opportunity_cost_usd: float


class QueuePositionImpactOut(BaseModel):
    expected_queue_position_loss: int
    expected_fill_probability_loss_pct: float
    expected_adverse_selection_cost_usd: float
    expected_spread_capture_loss_usd: float


class TimelineEventOut(BaseModel):
    offset_seconds: float
    order_index: int
    event: str
    detail: str


class SurvivalEstimateOut(BaseModel):
    breach_probability_5s: float
    breach_probability_10s: float
    expected_breach_seconds: float


class RiskCurvePointOut(BaseModel):
    horizon_seconds: int
    estimated_risk_usd: float


class InterventionOut(BaseModel):
    action: str
    expected_p99_reduction_pct: float
    expected_throughput_gain_pct: float
    rationale: str


class DegradationEvaluationOut(BaseModel):
    run_id: int
    prediction_state: str
    degradation_class: str
    warning_order_index: Optional[int] = None
    breach_order_index: Optional[int] = None
    lead_orders: int
    lead_time_seconds: float
    false_alarm: bool
    detected_before_breach: bool
    confidence_pct: float
    precision_proxy: float
    recall_proxy: float
    top_root_causes: List[RootCauseOut]
    causal_timeline: List[TimelineEventOut]
    survival: SurvivalEstimateOut
    risk_curve: List[RiskCurvePointOut]
    recommended_interventions: List[InterventionOut]
    economic_impact: EconomicImpactOut
    queue_position_impact: QueuePositionImpactOut


def health_to_severity(h: float) -> str:
    if h >= 80:
        return "OK"
    if h >= 50:
        return "WARNING"
    if h >= 25:
        return "CRITICAL"
    return "FATAL"


def _confidence_from_snapshot(snap: dict) -> float:
    health = snap.get("health_score", 100.0) or 100.0
    d2 = snap.get("mahalanobis_d2", 0.0) or 0.0
    confidence = 45.0 + min(d2 * 1.15, 35.0) + min((100.0 - health) * 0.28, 20.0)
    return round(max(0.0, min(confidence, 99.0)), 1)


def _root_causes_from_snapshot(snap: dict) -> List[RootCauseOut]:
    causes = []
    for i, name in enumerate(FEATURE_NAMES):
        causes.append(RootCauseOut(
            feature=name,
            attribution_pct=round((snap.get(f"a{i}", 0.0) or 0.0) * 100.0, 2),
            current_value=round(snap.get(f"f{i}", 0.0) or 0.0, 4),
        ))
    causes.sort(key=lambda item: item.attribution_pct, reverse=True)
    return causes[:3]


def _economic_impact(lead_orders: int, confidence_pct: float, top_causes: List[RootCauseOut]) -> EconomicImpactOut:
    queue_pressure = next((c.attribution_pct for c in top_causes if c.feature == "queue_pressure"), 0.0)
    spread_instability = next((c.attribution_pct for c in top_causes if c.feature in {"sweep_depth", "queue_entropy"}), 0.0)
    jitter = next((c.attribution_pct for c in top_causes if c.feature == "heartbeat_wobble"), 0.0)

    confidence = confidence_pct / 100.0
    missed_fills = int(max(0, lead_orders) * confidence * (0.015 + queue_pressure / 6000.0))
    spread_loss = round(missed_fills * (2.0 + spread_instability / 18.0), 2)
    opportunity_cost = round(spread_loss * (1.35 + jitter / 100.0), 2)
    return EconomicImpactOut(
        estimated_missed_fills=missed_fills,
        estimated_spread_loss_usd=spread_loss,
        estimated_opportunity_cost_usd=opportunity_cost,
    )


def _queue_position_impact(lead_orders: int,
                           confidence_pct: float,
                           top_causes: List[RootCauseOut],
                           economic: EconomicImpactOut) -> QueuePositionImpactOut:
    if lead_orders <= 0:
        return QueuePositionImpactOut(
            expected_queue_position_loss=0,
            expected_fill_probability_loss_pct=0.0,
            expected_adverse_selection_cost_usd=0.0,
            expected_spread_capture_loss_usd=0.0,
        )
    queue_pressure = next((c.attribution_pct for c in top_causes if c.feature == "queue_pressure"), 0.0)
    queue_entropy = next((c.attribution_pct for c in top_causes if c.feature == "queue_entropy"), 0.0)
    cancel_skew = next((c.attribution_pct for c in top_causes if c.feature == "cancel_skew"), 0.0)
    fill_var = next((c.attribution_pct for c in top_causes if c.feature == "fill_variance"), 0.0)

    confidence = confidence_pct / 100.0
    churn_factor = 1.0 + (queue_pressure + queue_entropy + cancel_skew) / 100.0
    position_loss = int(max(0, lead_orders) * confidence * 0.0007 * churn_factor)
    fill_probability_loss = min(65.0, position_loss * 0.18 + fill_var * 0.08 + queue_pressure * 0.05)
    adverse_selection = round((position_loss * 11.5 + fill_probability_loss * 140.0) * confidence, 2)
    spread_capture_loss = round(economic.estimated_spread_loss_usd + position_loss * 5.25, 2)
    return QueuePositionImpactOut(
        expected_queue_position_loss=position_loss,
        expected_fill_probability_loss_pct=round(fill_probability_loss, 2),
        expected_adverse_selection_cost_usd=adverse_selection,
        expected_spread_capture_loss_usd=spread_capture_loss,
    )


def _degradation_class(top_causes: List[RootCauseOut], run: dict) -> str:
    top = top_causes[0].feature if top_causes else "unknown"
    mode = run.get("mode", "") or ""
    regime = run.get("regime", "") or ""
    if top in {"queue_pressure", "queue_entropy"}:
        return "QUEUE_CONGESTION"
    if top in {"heartbeat_wobble", "system_lag"}:
        return "CPU_CONTENTION" if mode != "streaming" else "NETWORK_JITTER"
    if top in {"sweep_depth", "fill_variance"} or regime in {"flash_crash", "toxic_sweep", "opening_burst"}:
        return "MARKET_STRESS"
    if top == "cancel_skew" or regime in {"quote_stuffing", "cancel_storm"}:
        return "MATCHING_HOTSPOT"
    if mode in {"venue", "chaos"}:
        return "RISK_LAYER_SATURATION"
    return "UNKNOWN"


def _causal_timeline(snapshots: List[dict], warning: Optional[dict], breach_order: Optional[int]) -> List[TimelineEventOut]:
    if not snapshots:
        return []
    base_order = snapshots[0].get("order_index", 0) or 0
    throughput_orders_per_s = 250000.0
    baseline = [
        snapshots[0].get("f0", 0.0) or 0.0,
        snapshots[0].get("f1", 0.0) or 0.0,
        snapshots[0].get("f2", 0.0) or 0.0,
        snapshots[0].get("f3", 0.0) or 0.0,
        snapshots[0].get("f4", 0.0) or 0.0,
        snapshots[0].get("f5", 0.0) or 0.0,
        snapshots[0].get("f6", 0.0) or 0.0,
        snapshots[0].get("f7", 0.0) or 0.0,
    ]

    events: List[TimelineEventOut] = []
    labels = {
        0: "ack latency mean rises",
        1: "fill latency variance increases",
        2: "cancel latency skew rises",
        3: "sweep depth expands",
        4: "queue entropy destabilizes",
        5: "heartbeat jitter rises",
        6: "queue growth accelerates",
        7: "system lag rises",
    }

    for idx in [5, 6, 1, 0, 2, 3, 4, 7]:
        base = baseline[idx]
        threshold = abs(base) * 1.20 + 1e-9
        found = next((s for s in snapshots if abs((s.get(f"f{idx}", 0.0) or 0.0) - base) > threshold), None)
        if found:
            order = found.get("order_index", 0) or 0
            events.append(TimelineEventOut(
                offset_seconds=round((order - base_order) / throughput_orders_per_s, 4),
                order_index=order,
                event=labels[idx],
                detail=f"{FEATURE_NAMES[idx]}={round(found.get(f'f{idx}', 0.0) or 0.0, 4)}",
            ))

    if warning:
        order = warning.get("order_index", 0) or 0
        events.append(TimelineEventOut(
            offset_seconds=round((order - base_order) / throughput_orders_per_s, 4),
            order_index=order,
            event="degradation warning emitted",
            detail=f"health={round(warning.get('health_score', 100.0) or 100.0, 1)}, D2={round(warning.get('mahalanobis_d2', 0.0) or 0.0, 2)}",
        ))
    if breach_order is not None:
        events.append(TimelineEventOut(
            offset_seconds=round((breach_order - base_order) / throughput_orders_per_s, 4),
            order_index=breach_order,
            event="latency/model breach observed",
            detail="first severe predictor state or latency spike breach",
        ))

    events.sort(key=lambda ev: (ev.order_index, ev.event))
    merged: List[TimelineEventOut] = []
    for ev in events:
        if merged and merged[-1].order_index == ev.order_index:
            prev = merged[-1]
            merged[-1] = TimelineEventOut(
                offset_seconds=prev.offset_seconds,
                order_index=prev.order_index,
                event=f"{prev.event}; {ev.event}",
                detail=f"{prev.detail} / {ev.detail}",
            )
        else:
            merged.append(ev)
    return merged[:8]


def _survival(confidence_pct: float, horizon_seconds: float, state: str) -> SurvivalEstimateOut:
    if state == "HEALTHY":
        return SurvivalEstimateOut(breach_probability_5s=3.0, breach_probability_10s=6.0, expected_breach_seconds=180.0)
    base = max(0.05, min(confidence_pct / 100.0, 0.99))
    expected = max(1.0, min(horizon_seconds if horizon_seconds > 0 else 30.0, 180.0))
    p5 = min(99.0, 100.0 * base * (1.0 - pow(2.718281828, -5.0 / expected)))
    p10 = min(99.0, 100.0 * base * (1.0 - pow(2.718281828, -10.0 / expected)))
    return SurvivalEstimateOut(
        breach_probability_5s=round(p5, 1),
        breach_probability_10s=round(max(p10, p5), 1),
        expected_breach_seconds=round(expected, 2),
    )


def _risk_curve(economic: EconomicImpactOut, survival: SurvivalEstimateOut) -> List[RiskCurvePointOut]:
    base = economic.estimated_spread_loss_usd + economic.estimated_opportunity_cost_usd
    if base <= 0:
        return [
            RiskCurvePointOut(horizon_seconds=0, estimated_risk_usd=0.0),
            RiskCurvePointOut(horizon_seconds=10, estimated_risk_usd=0.0),
            RiskCurvePointOut(horizon_seconds=30, estimated_risk_usd=0.0),
        ]
    return [
        RiskCurvePointOut(horizon_seconds=0, estimated_risk_usd=round(base * 0.35, 2)),
        RiskCurvePointOut(horizon_seconds=10, estimated_risk_usd=round(base * (1.0 + survival.breach_probability_10s / 100.0), 2)),
        RiskCurvePointOut(horizon_seconds=30, estimated_risk_usd=round(base * (1.8 + survival.breach_probability_10s / 55.0), 2)),
    ]


def _interventions(degradation_class: str, top_causes: List[RootCauseOut]) -> List[InterventionOut]:
    top = top_causes[0].feature if top_causes else "unknown"
    mapping = {
        "QUEUE_CONGESTION": [
            ("enable protective throttling", 34.0, 12.0, "Queue pressure and entropy dominate the warning."),
            ("throttle cancels by 15%", 21.0, 8.0, "Cancel pressure can reduce book churn during congestion."),
        ],
        "CPU_CONTENTION": [
            ("move matching core", 27.0, 9.0, "Heartbeat wobble/system lag suggests scheduler or CPU contention."),
            ("disable expensive telemetry", 16.0, 6.0, "Reduces non-essential work while preserving core matching."),
        ],
        "MARKET_STRESS": [
            ("enable toxic sweep defense", 31.0, 5.0, "Sweep depth/fill variance indicate market-path stress."),
            ("tighten auction halt heuristic", 18.0, 3.0, "Limits deep traversal under bursty flow."),
        ],
        "RISK_LAYER_SATURATION": [
            ("reduce risk checks to cached fast path", 22.0, 14.0, "Risk-layer work appears to dominate degradation."),
            ("raise batch size for risk telemetry", 12.0, 5.0, "Cuts telemetry pressure during venue-mode stress."),
        ],
        "MATCHING_HOTSPOT": [
            ("rebalance hot symbols", 25.0, 10.0, "Matching/cancel skew suggests a localized book hotspot."),
            ("expand cancel map headroom", 13.0, 4.0, "Reduces lookup contention during cancel-heavy flow."),
        ],
    }
    items = mapping.get(degradation_class, [
        ("keep monitoring", 0.0, 0.0, f"No dominant intervention for top signal {top}."),
    ])
    return [
        InterventionOut(
            action=action,
            expected_p99_reduction_pct=p99,
            expected_throughput_gain_pct=tpt,
            rationale=rationale,
        )
        for action, p99, tpt, rationale in items
    ]


@router.get("/degradation/timeline/{run_id}", summary="Degradation score timeline for a run")
def get_degradation_timeline(run_id: int, limit: int = 500):
    db = get_db()
    row = db.execute("SELECT run_id FROM runs WHERE run_id=?", (run_id,)).fetchone()
    if not row:
        raise HTTPException(status_code=404, detail="Run not found")

    rows = db.execute(
        "SELECT * FROM degradation_timeline WHERE run_id=? ORDER BY order_index ASC LIMIT ?",
        (run_id, limit),
    ).fetchall()
    if not rows:
        return [_snapshot_out(run_id, d) for d in _derived_snapshots(db, run_id, limit)]

    result = []
    for r in rows:
        result.append(_snapshot_out(run_id, dict(r)))
    return result


@router.get("/degradation/events/{run_id}", summary="Regime transition events for a run")
def get_degradation_events(run_id: int):
    db = get_db()
    row = db.execute("SELECT run_id FROM runs WHERE run_id=?", (run_id,)).fetchone()
    if not row:
        raise HTTPException(status_code=404, detail="Run not found")

    rows = db.execute(
        "SELECT * FROM degradation_events WHERE run_id=? ORDER BY order_index ASC",
        (run_id,),
    ).fetchall()

    result = []
    for r in rows:
        d = dict(r)
        old_r = d.get("old_regime", 0) or 0
        new_r = d.get("new_regime", 0) or 0
        result.append(DegradationEventOut(
            event_id=d.get("event_id", 0),
            run_id=run_id,
            order_index=d.get("order_index", 0),
            timestamp_ns=d.get("timestamp_ns", 0),
            old_regime=old_r,
            old_regime_label=REGIME_LABELS.get(old_r, "UNKNOWN"),
            new_regime=new_r,
            new_regime_label=REGIME_LABELS.get(new_r, "UNKNOWN"),
            mahalanobis_d2=d.get("mahalanobis_d2", 0.0) or 0.0,
            health_score=d.get("health_score", 100.0) or 100.0,
            description=d.get("description", ""),
        ))
    if not result:
        derived = _derived_snapshots(db, run_id, 5000)
        prev = None
        event_id = 1
        for snap in derived:
            regime = snap.get("regime", 0) or 0
            if prev is None:
                prev = regime
                continue
            if regime != prev:
                result.append(DegradationEventOut(
                    event_id=event_id,
                    run_id=run_id,
                    order_index=snap.get("order_index", 0),
                    timestamp_ns=0,
                    old_regime=prev,
                    old_regime_label=REGIME_LABELS.get(prev, "UNKNOWN"),
                    new_regime=regime,
                    new_regime_label=f"DERIVED_{REGIME_LABELS.get(regime, 'UNKNOWN')}",
                    mahalanobis_d2=snap.get("mahalanobis_d2", 0.0),
                    health_score=snap.get("health_score", 100.0),
                    description="Derived from spike latency, queue wait, match path, and class attribution.",
                ))
                prev = regime
                event_id += 1
    return result


@router.get("/degradation/score/{run_id}", response_model=LatestDegradationScore,
            summary="Latest degradation score / regime for a run")
def get_degradation_score(run_id: int):
    db = get_db()
    row = db.execute("SELECT run_id FROM runs WHERE run_id=?", (run_id,)).fetchone()
    if not row:
        raise HTTPException(status_code=404, detail="Run not found")

    snap_row = db.execute(
        "SELECT * FROM degradation_timeline WHERE run_id=? ORDER BY order_index DESC LIMIT 1",
        (run_id,),
    ).fetchone()

    if not snap_row:
        derived = _derived_snapshots(db, run_id, 5000)
        if derived:
            d = derived[-1]
            h = d.get("health_score", 100.0) or 100.0
            regime = d.get("regime", 0) or 0
            return LatestDegradationScore(
                run_id=run_id,
                health_score=h,
                mahalanobis_d2=d.get("mahalanobis_d2", 0.0) or 0.0,
                regime=regime,
                regime_label=f"DERIVED_{REGIME_LABELS.get(regime, 'UNKNOWN')}",
                horizon_seconds=d.get("horizon_seconds", 0.0) or 0.0,
                severity=health_to_severity(h),
            )
        return LatestDegradationScore(
            run_id=run_id, health_score=0.0, mahalanobis_d2=0.0,
            regime=0, regime_label="NO_EVIDENCE", horizon_seconds=0.0, severity="NO_DATA",
        )

    d = dict(snap_row)
    regime = d.get("regime", 0) or 0
    h = d.get("health_score", 100.0) or 100.0
    return LatestDegradationScore(
        run_id=run_id,
        health_score=h,
        mahalanobis_d2=d.get("mahalanobis_d2", 0.0) or 0.0,
        regime=regime,
        regime_label=REGIME_LABELS.get(regime, "UNKNOWN"),
        horizon_seconds=d.get("horizon_seconds", 180.0) or 180.0,
        severity=health_to_severity(h),
    )


@router.get("/degradation/heatmap/{run_id}", summary="Feature correlation heatmap from last snapshot")
def get_degradation_heatmap(run_id: int):
    db = get_db()
    row = db.execute("SELECT run_id FROM runs WHERE run_id=?", (run_id,)).fetchone()
    if not row:
        raise HTTPException(status_code=404, detail="Run not found")


    rows = db.execute(
        "SELECT f0,f1,f2,f3,f4,f5,f6,f7 FROM degradation_timeline WHERE run_id=? ORDER BY order_index DESC LIMIT 50",
        (run_id,),
    ).fetchall()

    if not rows:
        derived = _derived_snapshots(db, run_id, 200)
        rows = [
            {f"f{i}": d.get(f"f{i}", 0.0) or 0.0 for i in range(8)}
            for d in derived
        ]
    if not rows:
        return {"run_id": run_id, "features": FEATURE_NAMES, "matrix": []}

    n = len(rows)
    cols = [[dict(r).get(f"f{j}", 0.0) or 0.0 for r in rows] for j in range(8)]


    means = [sum(col) / n for col in cols]


    def cov(a, b, ma, mb):
        return sum((a[i] - ma) * (b[i] - mb) for i in range(n)) / max(n - 1, 1)

    def std(col, m):
        v = sum((x - m) ** 2 for x in col) / max(len(col) - 1, 1)
        return v ** 0.5

    stds = [std(cols[j], means[j]) for j in range(8)]
    matrix = []
    for i in range(8):
        row_data = []
        for j in range(8):
            if stds[i] < 1e-10 or stds[j] < 1e-10:
                row_data.append(1.0 if i == j else 0.0)
            else:
                row_data.append(cov(cols[i], cols[j], means[i], means[j]) / (stds[i] * stds[j]))
        matrix.append(row_data)

    return {"run_id": run_id, "features": FEATURE_NAMES, "matrix": matrix}


@router.get("/degradation/postmortem/{run_id}", summary="Failure postmortem analysis")
def get_degradation_postmortem(run_id: int):
    db = get_db()
    run_row = db.execute("SELECT * FROM runs WHERE run_id=?", (run_id,)).fetchone()
    if not run_row:
        raise HTTPException(status_code=404, detail="Run not found")

    run = dict(run_row)

    events_rows = db.execute(
        "SELECT * FROM degradation_events WHERE run_id=? ORDER BY order_index ASC",
        (run_id,),
    ).fetchall()

    last_snap = db.execute(
        "SELECT * FROM degradation_timeline WHERE run_id=? ORDER BY order_index DESC LIMIT 1",
        (run_id,),
    ).fetchone()
    derived = []
    if not last_snap:
        derived = _derived_snapshots(db, run_id, 5000)
        last_snap = derived[-1] if derived else None

    events = []
    for ev in events_rows:
        d = dict(ev)
        old_r = d.get("old_regime", 0) or 0
        new_r = d.get("new_regime", 0) or 0
        events.append({
            "order_index": d.get("order_index", 0),
            "old_regime": REGIME_LABELS.get(old_r, "UNKNOWN"),
            "new_regime": REGIME_LABELS.get(new_r, "UNKNOWN"),
            "mahalanobis_d2": d.get("mahalanobis_d2", 0.0),
            "health_score": d.get("health_score", 100.0),
            "description": d.get("description", ""),
        })

    final_health = 0.0
    final_regime_label = "NO_EVIDENCE"
    severity = "NO_DATA"
    causal_attribution = {}
    if last_snap:
        d = dict(last_snap)
        final_health = d.get("health_score", 100.0) or 100.0
        regime = d.get("regime", 0) or 0
        final_regime_label = REGIME_LABELS.get(regime, "UNKNOWN")
        if d.get("derived"):
            final_regime_label = f"DERIVED_{final_regime_label}"
        severity = health_to_severity(final_health)
        for i, name in enumerate(FEATURE_NAMES):
            causal_attribution[name] = round((d.get(f"a{i}", 0.0) or 0.0) * 100, 2)
    if not events and derived:
        prev = derived[0].get("regime", 0) or 0
        for snap in derived[1:]:
            regime = snap.get("regime", 0) or 0
            if regime != prev:
                events.append({
                    "order_index": snap.get("order_index", 0),
                    "old_regime": REGIME_LABELS.get(prev, "UNKNOWN"),
                    "new_regime": f"DERIVED_{REGIME_LABELS.get(regime, 'UNKNOWN')}",
                    "mahalanobis_d2": snap.get("mahalanobis_d2", 0.0),
                    "health_score": snap.get("health_score", 100.0),
                    "description": "Derived transition from spike telemetry.",
                })
                prev = regime

    return {
        "run_id": run_id,
        "regime": run.get("regime", "normal"),
        "inject_failure": run.get("inject_failure", "none"),
        "final_health_score": final_health,
        "final_regime": final_regime_label,
        "severity": severity,
        "regime_transitions": events,
        "causal_attribution_pct": causal_attribution,
        "feature_names": FEATURE_NAMES,
    }


@router.get("/degradation/evaluation/{run_id}", response_model=DegradationEvaluationOut,
            summary="Predictor lead-time and impact evaluation for a run")
def get_degradation_evaluation(run_id: int):
    db = get_db()
    run_row = db.execute("SELECT * FROM runs WHERE run_id=?", (run_id,)).fetchone()
    if not run_row:
        raise HTTPException(status_code=404, detail="Run not found")
    run = dict(run_row)

    snapshots = [dict(r) for r in db.execute(
        "SELECT * FROM degradation_timeline WHERE run_id=? ORDER BY order_index ASC",
        (run_id,),
    ).fetchall()]
    if not snapshots:
        snapshots = _derived_snapshots(db, run_id, 5000)

    if not snapshots:
        return DegradationEvaluationOut(
            run_id=run_id,
            prediction_state="NO_SIGNAL",
            degradation_class="UNKNOWN",
            lead_orders=0,
            lead_time_seconds=0.0,
            false_alarm=False,
            detected_before_breach=False,
            confidence_pct=0.0,
            precision_proxy=0.0,
            recall_proxy=0.0,
            top_root_causes=[],
            causal_timeline=[],
            survival=SurvivalEstimateOut(
                breach_probability_5s=0.0,
                breach_probability_10s=0.0,
                expected_breach_seconds=180.0,
            ),
            risk_curve=[],
            recommended_interventions=[],
            economic_impact=EconomicImpactOut(
                estimated_missed_fills=0,
                estimated_spread_loss_usd=0.0,
                estimated_opportunity_cost_usd=0.0,
            ),
            queue_position_impact=QueuePositionImpactOut(
                expected_queue_position_loss=0,
                expected_fill_probability_loss_pct=0.0,
                expected_adverse_selection_cost_usd=0.0,
                expected_spread_capture_loss_usd=0.0,
            ),
        )

    warning = next((s for s in snapshots if (s.get("health_score", 100.0) or 100.0) < 80.0 or (s.get("regime", 0) or 0) != 0), None)
    model_breach = next((s for s in snapshots if (s.get("health_score", 100.0) or 100.0) < 25.0 or (s.get("regime", 0) or 0) == 6), None)

    metrics = db.execute("SELECT p99_ns FROM metrics WHERE run_id=?", (run_id,)).fetchone()
    latency_threshold = max((dict(metrics).get("p99_ns", 0) if metrics else 0) or 0, 10000)
    spike = db.execute(
        "SELECT order_id,total_ns FROM spikes WHERE run_id=? AND total_ns>=? ORDER BY order_id ASC LIMIT 1",
        (run_id, latency_threshold),
    ).fetchone()

    breach_order = None
    if spike:
        breach_order = dict(spike).get("order_id", 0)
    if model_breach:
        model_order = model_breach.get("order_index", 0)
        breach_order = model_order if breach_order is None else min(breach_order, model_order)

    warning_order = warning.get("order_index", 0) if warning else None
    detected_before_breach = warning_order is not None and breach_order is not None and warning_order < breach_order
    false_alarm = warning_order is not None and breach_order is None
    lead_orders = max(0, (breach_order or 0) - (warning_order or 0)) if detected_before_breach else 0

    throughput_row = db.execute("SELECT throughput FROM metrics WHERE run_id=?", (run_id,)).fetchone()
    throughput = (dict(throughput_row).get("throughput", 0) if throughput_row else 0) or 0
    lead_time_seconds = round(lead_orders / throughput, 6) if throughput > 0 else 0.0

    evidence_snap = warning or snapshots[-1]
    confidence = _confidence_from_snapshot(evidence_snap) if warning else 0.0
    precision_proxy = 1.0 if detected_before_breach else (0.0 if false_alarm else 0.5)
    recall_proxy = 1.0 if detected_before_breach else (0.0 if breach_order is not None else 0.5)
    top_causes = _root_causes_from_snapshot(evidence_snap)

    if detected_before_breach:
        state = "EARLY_WARNING"
    elif false_alarm:
        state = "FALSE_ALARM"
    elif breach_order is not None:
        state = "MISSED_BREACH"
    elif warning_order is not None:
        state = "WATCH"
    else:
        state = "HEALTHY"

    degradation_class = _degradation_class(top_causes, run)
    economic = _economic_impact(lead_orders, confidence, top_causes)
    queue_impact = _queue_position_impact(lead_orders, confidence, top_causes, economic)
    survival = _survival(confidence, evidence_snap.get("horizon_seconds", 180.0) or 180.0, state)

    return DegradationEvaluationOut(
        run_id=run_id,
        prediction_state=state,
        degradation_class=degradation_class,
        warning_order_index=warning_order,
        breach_order_index=breach_order,
        lead_orders=lead_orders,
        lead_time_seconds=lead_time_seconds,
        false_alarm=false_alarm,
        detected_before_breach=detected_before_breach,
        confidence_pct=confidence,
        precision_proxy=precision_proxy,
        recall_proxy=recall_proxy,
        top_root_causes=top_causes,
        causal_timeline=_causal_timeline(snapshots, warning, breach_order),
        survival=survival,
        risk_curve=_risk_curve(economic, survival),
        recommended_interventions=_interventions(degradation_class, top_causes),
        economic_impact=economic,
        queue_position_impact=queue_impact,
    )
