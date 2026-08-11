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
from routers import runs, metrics, spikes, compare, replay, regime, risk, degradation, incidents, kernel


app = FastAPI(
    title="Latency Forensics API",
    description="REST interface for the Latency Forensics Engine — matching engine observability platform.",
    version="2.0.0",
)


app.add_middleware(
    CORSMiddleware,
    allow_origins=[
        "http://localhost:3000",
        "http://127.0.0.1:3000",
        "http://localhost:5173",
        "http://127.0.0.1:5173",
        "http://localhost:5174",
        "http://127.0.0.1:5174",
    ],
    allow_methods=["*"],
    allow_headers=["*"],
)


app.include_router(runs.router,    prefix="/api/v1", tags=["Runs"])
app.include_router(metrics.router, prefix="/api/v1", tags=["Metrics"])
app.include_router(spikes.router,  prefix="/api/v1", tags=["Spikes"])
app.include_router(compare.router, prefix="/api/v1", tags=["Compare"])
app.include_router(replay.router,  prefix="/api/v1", tags=["Replay"])
app.include_router(regime.router,  prefix="/api/v1", tags=["Regime"])
app.include_router(risk.router,    prefix="/api/v1", tags=["Risk"])
app.include_router(degradation.router, prefix="/api/v1", tags=["Degradation"])
app.include_router(incidents.router, prefix="/api/v1", tags=["Incident Time Machine"])
app.include_router(kernel.router, prefix="/api/v1", tags=["Kernel Evidence"])


@app.get("/", tags=["Health"])
def root():
    return {
        "service": "latency-forensics-api",
        "version": "2.0.0",
        "status": "ok",
        "endpoints": [
            "/api/v1/runs",
            "/api/v1/metrics/stream  (SSE)",
            "/api/v1/metrics/history",
            "/api/v1/regime/current",
            "/api/v1/regime/info",
            "/api/v1/risk/config",
            "/api/v1/risk/telemetry",
            "/api/v1/kernel/snapshot",
            "/api/v1/kernel/correlation/{run_id}",
            "/api/v1/replay/status",
        ]
    }


@app.get("/health", tags=["Health"])
def health():
    return {"status": "ok"}
