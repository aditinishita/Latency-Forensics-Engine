"""Kernel evidence collection and trading-incident correlation endpoints."""

from __future__ import annotations

import json
import os
import time
from pathlib import Path
from typing import Any, Dict, Optional

from fastapi import APIRouter, HTTPException
from pydantic import BaseModel

from db import get_db
from environment import effective_env_quality

router = APIRouter()


class KernelCaptureRequest(BaseModel):
    run_id: Optional[int] = None
    order_index: Optional[int] = None


def _read_text(path: str) -> Optional[str]:
    try:
        return Path(path).read_text(encoding="utf-8", errors="replace")
    except OSError:
        return None


def _parse_pressure(path: str) -> Dict[str, Dict[str, float]]:
    text = _read_text(path)
    out: Dict[str, Dict[str, float]] = {}
    if not text:
        return out
    for line in text.splitlines():
        parts = line.split()
        if not parts:
            continue
        row: Dict[str, float] = {}
        for token in parts[1:]:
            if "=" not in token:
                continue
            key, value = token.split("=", 1)
            try:
                row[key] = float(value)
            except ValueError:
                pass
        out[parts[0]] = row
    return out


def _parse_proc_stat() -> Dict[str, int]:
    text = _read_text("/proc/stat")
    keys = {"intr", "ctxt", "processes", "procs_running", "procs_blocked"}
    out: Dict[str, int] = {}
    if not text:
        return out
    for line in text.splitlines():
        parts = line.split()
        if parts and parts[0] in keys and len(parts) > 1:
            try:
                out[parts[0]] = int(parts[1])
            except ValueError:
                pass
    return out


def _parse_vmstat() -> Dict[str, int]:
    text = _read_text("/proc/vmstat")
    wanted = {
        "pgfault", "pgmajfault", "pswpin", "pswpout",
        "numa_hit", "numa_miss", "numa_foreign",
        "numa_interleave", "numa_local", "numa_other",
    }
    out: Dict[str, int] = {}
    if not text:
        return out
    for line in text.splitlines():
        parts = line.split()
        if len(parts) == 2 and parts[0] in wanted:
            try:
                out[parts[0]] = int(parts[1])
            except ValueError:
                pass
    return out


def _parse_softirqs() -> Dict[str, int]:
    text = _read_text("/proc/softirqs")
    out: Dict[str, int] = {}
    if not text:
        return out
    for line in text.splitlines()[1:]:
        if ":" not in line:
            continue
        name, rest = line.split(":", 1)
        total = 0
        for token in rest.split():
            try:
                total += int(token)
            except ValueError:
                pass
        out[name.strip()] = total
    return out


def _interrupt_summary() -> Dict[str, Any]:
    text = _read_text("/proc/interrupts")
    if not text:
        return {"available": False}

    total = 0
    top = []
    for line in text.splitlines()[1:]:
        if ":" not in line:
            continue
        name, rest = line.split(":", 1)
        count = 0
        label_parts = []
        for token in rest.split():
            try:
                count += int(token)
            except ValueError:
                label_parts.append(token)
        total += count
        label = " ".join(label_parts[-3:]) if label_parts else name.strip()
        top.append({"source": name.strip(), "count": count, "label": label})
    top.sort(key=lambda item: item["count"], reverse=True)
    return {"available": True, "total": total, "top": top[:8]}


def _cpu_frequency() -> Dict[str, Any]:
    base = Path("/sys/devices/system/cpu/cpu0/cpufreq")
    cur = _read_text(str(base / "scaling_cur_freq"))
    gov = _read_text(str(base / "scaling_governor"))
    mhz = None
    if cur:
        try:
            mhz = round(int(cur.strip()) / 1000.0, 2)
        except ValueError:
            mhz = None
    return {
        "mhz": mhz,
        "governor": gov.strip() if gov else "unknown",
        "available": mhz is not None or gov is not None,
    }


def _first_value(source: Dict[str, Dict[str, float]], level: str, key: str) -> Optional[float]:
    value = source.get(level, {}).get(key)
    return float(value) if value is not None else None


def _quality(evidence: Dict[str, Any]) -> str:
    available = 0
    available += 1 if evidence["pressure"].get("cpu") else 0
    available += 1 if evidence["pressure"].get("memory") else 0
    available += 1 if evidence["proc_stat"] else 0
    available += 1 if evidence["vmstat"] else 0
    available += 1 if evidence["softirqs"] else 0
    available += 1 if evidence["interrupts"].get("available") else 0
    if available >= 5:
        return "HIGH"
    if available >= 3:
        return "PARTIAL"
    return "LOW"


def _delta(current: Optional[int], previous: Optional[int]) -> Optional[int]:
    if current is None or previous is None:
        return None
    return max(0, current - previous)


def _previous_total(previous: Optional[dict], key: str) -> Optional[int]:
    if not previous:
        return None
    try:
        parsed = json.loads(previous.get("evidence_json") or "{}")
    except json.JSONDecodeError:
        return None
    value = parsed.get("raw_totals", {}).get(key)
    return int(value) if value is not None else None


def _latest_snapshot(run_id: Optional[int]) -> Optional[dict]:
    db = get_db()
    if run_id is not None:
        row = db.execute(
            "SELECT * FROM kernel_snapshots WHERE run_id=? ORDER BY captured_at DESC LIMIT 1",
            (run_id,),
        ).fetchone()
    else:
        row = db.execute(
            "SELECT * FROM kernel_snapshots ORDER BY captured_at DESC LIMIT 1"
        ).fetchone()
    return dict(row) if row else None


def _build_snapshot(run_id: Optional[int], order_index: Optional[int]) -> Dict[str, Any]:
    previous = _latest_snapshot(run_id)
    pressure = {
        "cpu": _parse_pressure("/proc/pressure/cpu"),
        "memory": _parse_pressure("/proc/pressure/memory"),
        "io": _parse_pressure("/proc/pressure/io"),
    }
    stat = _parse_proc_stat()
    vmstat = _parse_vmstat()
    softirqs = _parse_softirqs()
    interrupts = _interrupt_summary()
    cpu_freq = _cpu_frequency()

    softirq_total = sum(softirqs.values()) if softirqs else None
    evidence = {
        "pressure": pressure,
        "proc_stat": stat,
        "vmstat": vmstat,
        "softirqs": softirqs,
        "interrupts": interrupts,
        "cpu_frequency": cpu_freq,
        "host": {
            "kernel": _read_text("/proc/sys/kernel/osrelease"),
            "hostname": _read_text("/proc/sys/kernel/hostname"),
        },
    }

    snapshot = {
        "run_id": run_id,
        "captured_at": int(time.time()),
        "order_index": order_index,
        "cpu_some_avg10": _first_value(pressure["cpu"], "some", "avg10"),
        "cpu_some_avg60": _first_value(pressure["cpu"], "some", "avg60"),
        "cpu_some_total": _first_value(pressure["cpu"], "some", "total"),
        "memory_some_avg10": _first_value(pressure["memory"], "some", "avg10"),
        "memory_full_avg10": _first_value(pressure["memory"], "full", "avg10"),
        "io_some_avg10": _first_value(pressure["io"], "some", "avg10"),
        "io_full_avg10": _first_value(pressure["io"], "full", "avg10"),
        "ctxt_delta": _delta(stat.get("ctxt"), _previous_total(previous, "ctxt_total")),
        "interrupt_delta": _delta(stat.get("intr"), _previous_total(previous, "interrupt_total")),
        "softirq_delta": _delta(softirq_total, _previous_total(previous, "softirq_total")),
        "net_rx_softirq_delta": _delta(softirqs.get("NET_RX"), _previous_total(previous, "net_rx_softirq_total")),
        "sched_softirq_delta": _delta(softirqs.get("SCHED"), _previous_total(previous, "sched_softirq_total")),
        "timer_softirq_delta": _delta(softirqs.get("TIMER"), _previous_total(previous, "timer_softirq_total")),
        "page_fault_delta": _delta(vmstat.get("pgfault"), _previous_total(previous, "page_fault_total")),
        "major_fault_delta": _delta(vmstat.get("pgmajfault"), _previous_total(previous, "major_fault_total")),
        "numa_miss_delta": _delta(vmstat.get("numa_miss"), _previous_total(previous, "numa_miss_total")),
        "procs_running": stat.get("procs_running"),
        "procs_blocked": stat.get("procs_blocked"),
        "cpu_freq_mhz": cpu_freq.get("mhz"),
        "cpu_governor": cpu_freq.get("governor"),
        "source_quality": _quality(evidence),
        "evidence": evidence,
        "raw_totals": {
            "ctxt_total": stat.get("ctxt"),
            "interrupt_total": stat.get("intr"),
            "softirq_total": softirq_total,
            "net_rx_softirq_total": softirqs.get("NET_RX"),
            "sched_softirq_total": softirqs.get("SCHED"),
            "timer_softirq_total": softirqs.get("TIMER"),
            "page_fault_total": vmstat.get("pgfault"),
            "major_fault_total": vmstat.get("pgmajfault"),
            "numa_miss_total": vmstat.get("numa_miss"),
        },
    }
    snapshot["classification"] = _classify_snapshot(snapshot)
    return snapshot


def _classify_snapshot(snapshot: Dict[str, Any]) -> str:
    cpu_avg = snapshot.get("cpu_some_avg10") or 0.0
    mem_full = snapshot.get("memory_full_avg10") or 0.0
    io_full = snapshot.get("io_full_avg10") or 0.0
    major_fault_delta = snapshot.get("major_fault_delta") or 0
    net_rx_delta = snapshot.get("net_rx_softirq_delta") or 0
    sched_delta = snapshot.get("sched_softirq_delta") or 0
    procs_blocked = snapshot.get("procs_blocked") or 0

    if major_fault_delta > 0 or mem_full >= 1.0:
        return "MEMORY_PRESSURE"
    if io_full >= 1.0 or procs_blocked > 0:
        return "IO_PRESSURE"
    if cpu_avg >= 10.0 or sched_delta > 50_000:
        return "SCHEDULER_INTERFERENCE"
    if net_rx_delta > 100_000:
        return "NETWORK_SOFTIRQ_BURST"
    return "KERNEL_STABLE"


def _insert_snapshot(snapshot: Dict[str, Any]) -> Dict[str, Any]:
    db = get_db()
    evidence_json = json.dumps({
        "evidence": snapshot["evidence"],
        "raw_totals": snapshot["raw_totals"],
    }, sort_keys=True)
    row = db.execute(
        """
        INSERT INTO kernel_snapshots (
            run_id, captured_at, order_index,
            cpu_some_avg10, cpu_some_avg60, cpu_some_total,
            memory_some_avg10, memory_full_avg10,
            io_some_avg10, io_full_avg10,
            ctxt_delta, interrupt_delta, softirq_delta,
            net_rx_softirq_delta, sched_softirq_delta, timer_softirq_delta,
            page_fault_delta, major_fault_delta, numa_miss_delta,
            procs_running, procs_blocked, cpu_freq_mhz, cpu_governor,
            source_quality, classification, evidence_json
        ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
        """,
        (
            snapshot["run_id"], snapshot["captured_at"], snapshot["order_index"],
            snapshot["cpu_some_avg10"], snapshot["cpu_some_avg60"], snapshot["cpu_some_total"],
            snapshot["memory_some_avg10"], snapshot["memory_full_avg10"],
            snapshot["io_some_avg10"], snapshot["io_full_avg10"],
            snapshot["ctxt_delta"], snapshot["interrupt_delta"], snapshot["softirq_delta"],
            snapshot["net_rx_softirq_delta"], snapshot["sched_softirq_delta"], snapshot["timer_softirq_delta"],
            snapshot["page_fault_delta"], snapshot["major_fault_delta"], snapshot["numa_miss_delta"],
            snapshot["procs_running"], snapshot["procs_blocked"], snapshot["cpu_freq_mhz"], snapshot["cpu_governor"],
            snapshot["source_quality"], snapshot["classification"], evidence_json,
        ),
    )
    db.commit()
    snapshot["snapshot_id"] = row.lastrowid
    return snapshot


def _snapshot_out(snapshot: Dict[str, Any]) -> Dict[str, Any]:
    out = dict(snapshot)
    if "evidence_json" in out:
        try:
            parsed = json.loads(out["evidence_json"])
            out["evidence"] = parsed.get("evidence", {})
            out["raw_totals"] = parsed.get("raw_totals", {})
        except json.JSONDecodeError:
            out["evidence"] = {}
            out["raw_totals"] = {}
        del out["evidence_json"]
    return out


def _market_condition(run: dict, metric: Optional[dict]) -> str:
    regime = run.get("regime") or "normal"
    mode = run.get("mode") or "benchmark"
    if metric and (metric.get("p999_ns") or 0) >= 100_000:
        return f"{regime} tail latency pressure in {mode} mode"
    if (run.get("risk_rejects") or 0) > 0:
        return f"{regime} flow with risk backpressure"
    return f"{regime} flow with stable matching metrics"


def _correlation(run_id: int, snapshot: Dict[str, Any]) -> Dict[str, Any]:
    db = get_db()
    run = db.execute("SELECT * FROM runs WHERE run_id=?", (run_id,)).fetchone()
    if not run:
        raise HTTPException(status_code=404, detail="Run not found")
    metric = db.execute(
        "SELECT * FROM metrics WHERE run_id=? ORDER BY metric_id DESC LIMIT 1",
        (run_id,),
    ).fetchone()

    run_d = dict(run)
    run_d["env_quality"] = effective_env_quality(run_d.get("env_quality"))
    metric_d = dict(metric) if metric else None
    kernel = snapshot.get("classification", "KERNEL_STABLE")
    market = _market_condition(run_d, metric_d)
    p999 = (metric_d or {}).get("p999_ns") or 0

    confidence = 48.0
    if kernel != "KERNEL_STABLE":
        confidence += 24.0
    if p999 >= 100_000:
        confidence += 14.0
    if run_d.get("regime") in {"quote_stuffing", "cancel_storm", "toxic_sweep", "opening_burst"}:
        confidence += 8.0
    confidence = round(min(confidence, 96.0), 1)

    if kernel == "SCHEDULER_INTERFERENCE":
        attribution = "Scheduler pressure plausibly delayed matching or publication during the run."
        mitigation = "Pin engine and feed handlers to isolated cores; reduce colocated work on the matching socket."
    elif kernel == "NETWORK_SOFTIRQ_BURST":
        attribution = "Network softirq activity plausibly competed with market-data handling."
        mitigation = "Move RX queues away from the matching core and validate IRQ affinity/RPS settings."
    elif kernel == "MEMORY_PRESSURE":
        attribution = "Memory pressure or major faults plausibly amplified tail latency."
        mitigation = "Pre-fault hot memory, lock critical pages, and check allocator/NUMA placement."
    elif kernel == "IO_PRESSURE":
        attribution = "Blocked tasks or IO PSI indicate host pressure outside the matching loop."
        mitigation = "Move logging/replay IO away from the hot path and isolate benchmark storage."
    else:
        attribution = "Kernel evidence is stable; this incident is more likely explained by market or engine state."
        mitigation = "Prioritize market-regime, queue-pressure, and matching-hotspot mitigations."

    result = {
        "run_id": run_id,
        "snapshot_id": snapshot.get("snapshot_id"),
        "market_condition": market,
        "kernel_condition": kernel,
        "attribution": attribution,
        "confidence_pct": confidence,
        "mitigation": mitigation,
        "metric": metric_d,
        "run": run_d,
        "snapshot": _snapshot_out(snapshot),
    }

    db.execute(
        """
        INSERT INTO incident_kernel_correlation (
            run_id, snapshot_id, created_at, market_condition,
            kernel_condition, attribution, confidence_pct, mitigation
        ) VALUES (?, ?, ?, ?, ?, ?, ?, ?)
        """,
        (
            run_id, snapshot.get("snapshot_id"), int(time.time()), market,
            kernel, attribution, confidence, mitigation,
        ),
    )
    db.commit()
    return result


@router.get("/kernel/snapshot", summary="Read current kernel evidence without storing it")
def current_kernel_snapshot():
    return _snapshot_out(_build_snapshot(run_id=None, order_index=None))


@router.post("/kernel/snapshot", summary="Capture and store a kernel evidence snapshot")
def capture_kernel_snapshot(req: KernelCaptureRequest):
    if req.run_id is not None:
        db = get_db()
        run = db.execute("SELECT run_id FROM runs WHERE run_id=?", (req.run_id,)).fetchone()
        if not run:
            raise HTTPException(status_code=404, detail="Run not found")
    return _snapshot_out(_insert_snapshot(_build_snapshot(req.run_id, req.order_index)))


@router.get("/kernel/timeline/{run_id}", summary="Stored kernel evidence timeline for a run")
def kernel_timeline(run_id: int, limit: int = 200):
    db = get_db()
    rows = db.execute(
        """
        SELECT * FROM kernel_snapshots
        WHERE run_id=?
        ORDER BY captured_at DESC
        LIMIT ?
        """,
        (run_id, limit),
    ).fetchall()
    if not rows:
        run = db.execute("SELECT run_id FROM runs WHERE run_id=?", (run_id,)).fetchone()
        if not run:
            raise HTTPException(status_code=404, detail="Run not found")
        return [_snapshot_out(_insert_snapshot(_build_snapshot(run_id=run_id, order_index=None)))]
    return [_snapshot_out(dict(row)) for row in rows]


@router.get("/kernel/correlation/{run_id}", summary="Correlate market metrics with kernel evidence")
def kernel_correlation(run_id: int):
    snapshot = _latest_snapshot(run_id)
    if snapshot is None:
        snapshot = _insert_snapshot(_build_snapshot(run_id=run_id, order_index=None))
    return _correlation(run_id, snapshot)
