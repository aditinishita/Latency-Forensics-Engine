"""
Latency Forensics Engine — REST API Server
==========================================
Start with:
    cd api
    uvicorn main:app --host 0.0.0.0 --port 8000

Set DB_PATH env var to override the default ../latency.db path.
Set ENGINE_BIN env var to override the default ../build/bin/experiment_runner path.
"""

from fastapi import FastAPI
from fastapi.middleware.cors import CORSMiddleware

from api.routers import runs, metrics, spikes, compare, replay

app = FastAPI(
    title="Latency Forensics API",
    description="REST interface for the Latency Forensics Engine.",
    version="1.0.0",
)

# CORS — allow the React frontend at localhost:3000
app.add_middleware(
    CORSMiddleware,
    allow_origins=["http://localhost:3000", "http://127.0.0.1:3000"],
    allow_methods=["*"],
    allow_headers=["*"],
)

# Register routers under /api/v1 prefix
app.include_router(runs.router,    prefix="/api/v1", tags=["Runs"])
app.include_router(metrics.router, prefix="/api/v1", tags=["Metrics"])
app.include_router(spikes.router,  prefix="/api/v1", tags=["Spikes"])
app.include_router(compare.router, prefix="/api/v1", tags=["Compare"])
app.include_router(replay.router,  prefix="/api/v1", tags=["Replay"])


@app.get("/", tags=["Health"])
def root():
    return {"service": "latency-forensics-api", "version": "1.0.0", "status": "ok"}


@app.get("/health", tags=["Health"])
def health():
    return {"status": "ok"}
