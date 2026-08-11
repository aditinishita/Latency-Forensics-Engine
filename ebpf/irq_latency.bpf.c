
#include "vmlinux.h"
#include <bpf/bpf_helpers.h>
#include <bpf/bpf_tracing.h>

char LICENSE[] SEC("license") = "GPL";

struct irq_latency_event {
    u64 irq;
    u64 start_ns;
    u64 duration_ns;
    u32 cpu;
};

struct {
    __uint(type, BPF_MAP_TYPE_HASH);
    __uint(max_entries, 4096);
    __type(key, u64);
    __type(value, u64);
} irq_start SEC(".maps");

struct {
    __uint(type, BPF_MAP_TYPE_RINGBUF);
    __uint(max_entries, 1 << 20);
} irq_latency_events SEC(".maps");

SEC("tracepoint/irq/irq_handler_entry")
int trace_irq_entry(struct trace_event_raw_irq_handler_entry *ctx) {
    u64 irq = ctx->irq;
    u64 now = bpf_ktime_get_ns();
    bpf_map_update_elem(&irq_start, &irq, &now, BPF_ANY);
    return 0;
}

SEC("tracepoint/irq/irq_handler_exit")
int trace_irq_exit(struct trace_event_raw_irq_handler_exit *ctx) {
    u64 irq = ctx->irq;
    u64 *start = bpf_map_lookup_elem(&irq_start, &irq);
    if (!start) return 0;
    u64 now = bpf_ktime_get_ns();
    u64 duration = now - *start;
    if (duration > 50000) {
        struct irq_latency_event *event = bpf_ringbuf_reserve(&irq_latency_events, sizeof(*event), 0);
        if (event) {
            event->irq = irq;
            event->start_ns = *start;
            event->duration_ns = duration;
            event->cpu = bpf_get_smp_processor_id();
            bpf_ringbuf_submit(event, 0);
        }
    }
    bpf_map_delete_elem(&irq_start, &irq);
    return 0;
}
