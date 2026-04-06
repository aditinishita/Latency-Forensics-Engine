import math
from fastapi import APIRouter, HTTPException
from api.db import get_db
from api.models import CompareOut

router = APIRouter()


def _welch_p(a_p99: int, b_p99: int, n: int = 1) -> float:
    """Approximate two-sided Welch p-value from single-measurement comparison."""
    # For multi-run A/B the full Welch is computed in C++.
    # Here we do a lightweight comparison for the /compare endpoint.
    if a_p99 == 0 and b_p99 == 0:
        return 1.0
    delta = abs(float(a_p99) - float(b_p99))
    pooled = (float(a_p99) + float(b_p99)) / 2.0
    if pooled == 0:
        return 1.0
    t = delta / (pooled * 0.10 + 1.0)   # rough approximation
    p = math.erfc(t / math.sqrt(2.0))
    return max(0.0, min(1.0, p))


@router.get("/compare", response_model=CompareOut,
            summary="Compare latency metrics of two runs")
def compare_runs(runA: int, runB: int):
    db = get_db()

    a = db.execute("SELECT * FROM metrics WHERE run_id=?", (runA,)).fetchone()
    b = db.execute("SELECT * FROM metrics WHERE run_id=?", (runB,)).fetchone()

    if not a:
        raise HTTPException(status_code=404, detail=f"Run {runA} metrics not found")
    if not b:
        raise HTTPException(status_code=404, detail=f"Run {runB} metrics not found")

    a_p99 = a["p99_ns"] or 0
    b_p99 = b["p99_ns"] or 0
    delta = b_p99 - a_p99

    # SNR = |delta| / rough pooled stddev (use 10 % of mean as proxy)
    mean_p99 = (a_p99 + b_p99) / 2.0 if (a_p99 + b_p99) > 0 else 1.0
    snr = abs(delta) / (mean_p99 * 0.10 + 1.0)

    welch_p = _welch_p(a_p99, b_p99)

    # SIGNIFICANT: SNR > 2.0 AND p < 0.01
    significant = snr > 2.0 and welch_p < 0.01
    conclusion  = "SIGNIFICANT" if significant else "INCONCLUSIVE"

    return CompareOut(
        run_a        = runA,
        run_b        = runB,
        delta_p99_ns = delta,
        snr          = round(snr, 3),
        welch_p      = round(welch_p, 4),
        conclusion   = conclusion,
    )
