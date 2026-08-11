
#include "vmlinux.h"
#include <bpf/bpf_helpers.h>

char LICENSE[] SEC("license") = "GPL";

struct scheduler_event {
    u64 ts_ns;
    u32 prev_pid;
    u32 next_pid;
    u32 prev_cpu;
    u32 next_cpu;
    char prev_comm[16];
    char next_comm[16];
};

struct {
    __uint(type, BPF_MAP_TYPE_RINGBUF);
    __uint(max_entries, 1 << 20);
} scheduler_events SEC(".maps");

struct {
    __uint(type, BPF_MAP_TYPE_HASH);
    __uint(max_entries, 65536);
    __type(key, u32);
    __type(value, u32);
} last_cpu_by_pid SEC(".maps");

SEC("tracepoint/sched/sched_switch")
int trace_sched_switch(struct trace_event_raw_sched_switch *ctx) {
    u32 prev_pid = ctx->prev_pid;
    u32 next_pid = ctx->next_pid;
    u32 cpu = bpf_get_smp_processor_id();
    u32 *last_cpu = bpf_map_lookup_elem(&last_cpu_by_pid, &next_pid);

    if (last_cpu && *last_cpu != cpu) {
        struct scheduler_event *event = bpf_ringbuf_reserve(&scheduler_events, sizeof(*event), 0);
        if (!event) return 0;
        event->ts_ns = bpf_ktime_get_ns();
        event->prev_pid = prev_pid;
        event->next_pid = next_pid;
        event->prev_cpu = *last_cpu;
        event->next_cpu = cpu;
        __builtin_memcpy(event->prev_comm, ctx->prev_comm, sizeof(event->prev_comm));
        __builtin_memcpy(event->next_comm, ctx->next_comm, sizeof(event->next_comm));
        bpf_ringbuf_submit(event, 0);
    }

    bpf_map_update_elem(&last_cpu_by_pid, &next_pid, &cpu, BPF_ANY);
    return 0;
}
