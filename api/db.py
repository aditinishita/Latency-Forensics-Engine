import sqlite3
import os
from pathlib import Path

# Dynamically resolve latency-forensics/latency.db relative to this file
BASE_DIR = Path(__file__).resolve().parent.parent
default_db_path = str(BASE_DIR / "latency.db")

DB_PATH = os.getenv("DB_PATH", default_db_path)


def get_db() -> sqlite3.Connection:
    conn = sqlite3.connect(DB_PATH)
    conn.row_factory = sqlite3.Row
    # Enforce WAL for concurrent reads alongside C++ writer
    conn.execute("PRAGMA journal_mode=WAL;")
    return conn
