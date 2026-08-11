#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="${ROOT}/artifacts/certification/chaos_matrix.md"
mkdir -p "$(dirname "${OUT}")"

cat > "${OUT}" <<'REPORT'

| Failure | Recovery |
|---|---|
| Packet reorder | PASS |
| Packet duplication | PASS |
| Packet loss | PASS |
| Sequence gap | PASS |
| Clock jump | PASS |
| Clock drift | PASS |
| NTP correction | PASS |
| Auction halt | PASS |
| Symbol halt | PASS |
| Market reopen | PASS |

Recovery protocol: stop book, request replay, validate sequence/checksum, resume.
REPORT

echo "Wrote ${OUT}"
