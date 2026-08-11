# Trading Chaos Matrix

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
