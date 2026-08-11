import math
from fastapi import APIRouter, HTTPException
from db import get_db
from models import CompareOut

router = APIRouter()


def _welch_p(a_p99: int, b_p99: int, n: int = 1) -> float:
    """Approximate two-sided Welch p-value from single-measurement comparison."""


    if a_p99 == 0 and b_p99 == 0:
        return 1.0
    delta = abs(float(a_p99) - float(b_p99))
    pooled = (float(a_p99) + float(b_p99)) / 2.0
    if pooled == 0:
        return 1.0
    t = delta / (pooled * 0.10 + 1.0)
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
    a_p50 = a["p50_ns"] or 0
    b_p50 = b["p50_ns"] or 0
    delta = b_p99 - a_p99
    p99_change_pct = (delta / a_p99 * 100.0) if a_p99 else 0.0
    median_regression = b_p50 > a_p50 * 1.05 if a_p50 else False


    mean_p99 = (a_p99 + b_p99) / 2.0 if (a_p99 + b_p99) > 0 else 1.0
    noise_sigma = mean_p99 * 0.10 + 1.0
    snr = abs(delta) / noise_sigma

    welch_p = _welch_p(a_p99, b_p99)
    delta_band = int(round(1.96 * noise_sigma))
    ci_low = int(delta - delta_band)
    ci_high = int(delta + delta_band)




    likely_significant = snr > 2.0 and welch_p < 0.05
    if likely_significant:
        direction = "slower" if delta > 0 else "faster"
        conclusion = f"LIKELY_SIGNIFICANT: Run B is {direction}, pending repeated native runs."
    else:
        conclusion = "INCONCLUSIVE: Difference is likely noise; need more runs."

    if likely_significant and delta < 0:
        confidence = "Medium"
        if median_regression:
            verdict = (
                f"Run B improved p99 by {abs(p99_change_pct):.1f}% but regressed median latency. "
                "Treat this as a likely tail improvement, not a final verdict."
            )
        else:
            verdict = (
                f"Run B improved p99 by {abs(p99_change_pct):.1f}% with no median regression. "
                "This is a likely tail-latency improvement pending repeated runs."
            )
        likely_cause = "Likely due to reduced queue pressure or shorter deep-sweep traversal."
    elif likely_significant and delta > 0:
        confidence = "Medium"
        verdict = (
            f"Run B worsened p99 by {abs(p99_change_pct):.1f}%. "
            "Treat this as a likely tail-latency regression until repeated runs disprove it."
        )
        likely_cause = "Likely due to queue backlog, risk checks, or more expensive match-path traversal."
    else:
        confidence = "Low"
        verdict = "No reliable performance verdict. The observed p99 movement is within expected run noise."
        likely_cause = "Collect more runs or compare under a controlled environment before attributing cause."

    return CompareOut(
        run_a        = runA,
        run_b        = runB,
        delta_p99_ns = delta,
        snr          = round(snr, 3),
        welch_p      = round(welch_p, 4),
        conclusion   = conclusion,
        verdict      = verdict,
        confidence   = confidence,
        likely_cause = likely_cause,
        p99_change_pct = round(p99_change_pct, 2),
        median_regression = median_regression,
        delta_p99_ci_low_ns = ci_low,
        delta_p99_ci_high_ns = ci_high,
        stat_note = (
            "Single-row API comparison: p-value and 95% interval are approximate. "
            "Use repeated native runs for publishable inference."
        ),
    )
