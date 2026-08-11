
#include "vmlinux.h"
#include <bpf/bpf_core_read.h>
#include <bpf/bpf_endian.h>
#include <bpf/bpf_helpers.h>
#include <bpf/bpf_tracing.h>

char LICENSE[] SEC("license") = "GPL";

struct tcp_delay_event {
    u64 ts_ns;
    u32 pid;
    u32 cpu;
    u32 saddr;
    u32 daddr;
    u16 sport;
    u16 dport;
    u32 total_retrans;
};

struct {
    __uint(type, BPF_MAP_TYPE_RINGBUF);
    __uint(max_entries, 1 << 20);
} tcp_delay_events SEC(".maps");

SEC("kprobe/tcp_retransmit_skb")
int BPF_KPROBE(trace_tcp_retransmit_skb, struct sock *sk) {
    if (!sk) return 0;
    struct tcp_delay_event *event = bpf_ringbuf_reserve(&tcp_delay_events, sizeof(*event), 0);
    if (!event) return 0;

    event->ts_ns = bpf_ktime_get_ns();
    event->pid = bpf_get_current_pid_tgid() >> 32;
    event->cpu = bpf_get_smp_processor_id();
    event->saddr = BPF_CORE_READ(sk, __sk_common.skc_rcv_saddr);
    event->daddr = BPF_CORE_READ(sk, __sk_common.skc_daddr);
    event->sport = BPF_CORE_READ(sk, __sk_common.skc_num);
    event->dport = bpf_ntohs(BPF_CORE_READ(sk, __sk_common.skc_dport));
    event->total_retrans = BPF_CORE_READ((struct tcp_sock *)sk, total_retrans);

    bpf_ringbuf_submit(event, 0);
    return 0;
}
