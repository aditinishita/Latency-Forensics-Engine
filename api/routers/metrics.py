from fastapi import APIRouter, HTTPException
from api.db import get_db
from api.models import MetricOut

router = APIRouter()


@router.get("/runs/{run_id}/metrics", response_model=MetricOut,
            summary="Get latency metrics for a run")
def get_metrics(run_id: int):
    row = get_db().execute(
        "SELECT * FROM metrics WHERE run_id=?", (run_id,)
    ).fetchone()
    if not row:
        raise HTTPException(status_code=404, detail="Metrics not found for this run")
    return MetricOut(**dict(row))
