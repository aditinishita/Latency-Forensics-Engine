"""Path helpers that work in both local checkouts and Docker images."""

import os
from functools import lru_cache
from pathlib import Path


@lru_cache(maxsize=1)
def project_root() -> Path:
    env_root = os.getenv("APP_ROOT")
    if env_root:
        return Path(env_root)

    here = Path(__file__).resolve()
    for candidate in here.parents:
        if (candidate / "storage" / "schema.sql").exists():
            return candidate


    return here.parent.parent

