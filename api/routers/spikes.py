from fastapi import APIRouter, HTTPException
from api.db import get_db
from typing import List, Optional

router = APIRouter()


@router.get("/runs/{run_id}/spikes", summary="Get spike list for a run")
def get_spikes(run_id: int, limit: int = 1000, offset: int = 0,
               spike_class: Optional[str] = None):
    db = get_db()

    # Count total spikes for this run
    total = db.execute(
        "SELECT COUNT(*) FROM spikes WHERE run_id=?", (run_id,)
    ).fetchone()[0]

    # By-class breakdown
    class_rows = db.execute(
        "SELECT class, COUNT(*) as cnt FROM spikes WHERE run_id=? GROUP BY class",
        (run_id,)
    ).fetchall()
    by_class = {row["class"]: row["cnt"] for row in class_rows}

    # Paginated spike list, optionally filtered by class
    if spike_class:
        rows = db.execute(
            "SELECT * FROM spikes WHERE run_id=? AND class=? LIMIT ? OFFSET ?",
            (run_id, spike_class, limit, offset)
        ).fetchall()
    else:
        rows = db.execute(
            "SELECT * FROM spikes WHERE run_id=? LIMIT ? OFFSET ?",
            (run_id, limit, offset)
        ).fetchall()

    spikes = []
    for row in rows:
        d = dict(row)
        if "class" in d:
            d["spike_class"] = d.pop("class")
        spikes.append(d)

    return {
        "run_id":      run_id,
        "total_spikes": total,
        "by_class":    by_class,
        "spikes":      spikes,
    }
