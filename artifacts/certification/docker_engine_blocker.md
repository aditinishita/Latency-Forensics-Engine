# Docker Engine Recovery Note

Docker Desktop initially failed before the benchmark container could build/run, then recovered after restart/relaunch. The certification targets were built and the reduced-count artifact suite was executed in `ubuntu:24.04`.

Observed failures:

- `docker run ubuntu:24.04 ... apt-get install ...` failed with Docker/containerd storage I/O errors:
  - `Write error - write (5: Input/output error)`
  - `Problem closing the file /var/lib/dpkg/status - close (5: Input/output error)`
  - `write /var/lib/desktop-containerd/daemon/io.containerd.metadata.v1.bolt/meta.db: input/output error`
- Running the existing Redpanda image failed with a content-store blob I/O error:
  - `open /var/lib/desktop-containerd/daemon/io.containerd.content.v1.content/blobs/...: input/output error`
- After `docker desktop restart`, `docker info` returned:
  - `500 Internal Server Error`
  - route: `dockerDesktopLinuxEngine/v1.55/info`

Current status:

- Docker is no longer the active blocker.
- Packet-boundary, replay-scale, recovery, chaos, benchmark-machine, and certification artifacts were generated.
- Flamegraph, repeated replay certification, and NUMA-host evidence still need their dedicated runs.

If Docker returns the same I/O errors again:

1. Open Docker Desktop UI.
2. Run Troubleshoot -> Restart Docker Desktop.
3. If the I/O error remains, run Troubleshoot -> Clean / Purge data or reinstall Docker Desktop.
4. Re-run:

```bash
./scripts/run_hft_certification_suite.sh
```
