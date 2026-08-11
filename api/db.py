import sqlite3
import os
import threading
from paths import project_root


BASE_DIR = project_root()
default_db_path = str(BASE_DIR / "latency.db")

DB_PATH = os.getenv("DB_PATH", default_db_path)
_INIT_LOCK = threading.Lock()
_INITIALIZED = False


def get_db() -> sqlite3.Connection:
    global _INITIALIZED
    conn = sqlite3.connect(DB_PATH, timeout=30.0, isolation_level=None)
    conn.row_factory = sqlite3.Row

    conn.execute("PRAGMA journal_mode=DELETE;")
    conn.execute("PRAGMA synchronous=NORMAL;")
    conn.execute("PRAGMA busy_timeout=30000;")
    if not _INITIALIZED:
        with _INIT_LOCK:
            if not _INITIALIZED:
                with open(str(BASE_DIR / "storage" / "schema.sql")) as f:
                    conn.executescript(f.read())
                try:
                    conn.execute("ALTER TABLE runs ADD COLUMN inject_failure TEXT DEFAULT 'none';")
                except sqlite3.OperationalError:
                    pass
                _INITIALIZED = True
    return conn
