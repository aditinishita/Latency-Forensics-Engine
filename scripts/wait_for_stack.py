
import argparse
import sys
import time
from urllib.request import urlopen


def is_ready(url: str) -> bool:
    try:
        with urlopen(url, timeout=3) as response:
            return 200 <= response.status < 500
    except Exception:
        return False


def main() -> int:
    parser = argparse.ArgumentParser(description="Wait for dashboard stack endpoints.")
    parser.add_argument("--backend", default="http://localhost:8000/health")
    parser.add_argument("--frontend", default="http://localhost:5173")
    parser.add_argument("--timeout", type=float, default=120)
    args = parser.parse_args()

    deadline = time.time() + args.timeout
    pending = {args.backend, args.frontend}

    while time.time() < deadline:
      ready = {url for url in pending if is_ready(url)}
      pending -= ready
      if not pending:
          print("[wait] stack is ready")
          return 0
      time.sleep(2)

    print(f"[wait] timed out waiting for: {', '.join(sorted(pending))}", file=sys.stderr)
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
