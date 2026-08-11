# eBPF Kernel Probes

These probes capture kernel-side sources of tail latency:

- `scheduler_trace.bpf.c`: scheduler switches and CPU migration evidence.
- `irq_latency.bpf.c`: IRQ handlers above a latency threshold.
- `tcp_delay.bpf.c`: TCP retransmit and socket delay evidence.

Build with a libbpf-bootstrap style loader or `bpftool gen skeleton` on the target Linux benchmark host. The probes emit ring-buffer events that can be joined with incident timestamps from the Incident Time Machine.
