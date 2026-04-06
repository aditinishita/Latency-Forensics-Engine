#pragma once
#include <cstdint>

// PackedLatencyRecord: 16 bytes, written for every order.
// 4 per cache line. At 2M orders = 32 MB.
struct PackedLatencyRecord {
    uint32_t ingress_to_queue;  // t1 - t0: ingress to queue entry (TSC ticks)
    uint32_t queue_wait;        // t2 - t1: time order spent queued
    uint32_t match_latency;     // t4 - t3: time inside matching logic
    uint32_t publish_latency;   // t5 - t4: match end to publish
};
static_assert(sizeof(PackedLatencyRecord) == 16);

// FullLatencyRecord: 64 bytes, alignas(64). Cold path only.
// Stores 6 absolute TSC timestamps for spike expansion.
struct alignas(64) FullLatencyRecord {
    uint64_t t0;       // absolute TSC: order ingress
    uint64_t t1;       // absolute TSC: queue enter
    uint64_t t2;       // absolute TSC: queue exit
    uint64_t t3;       // absolute TSC: match start
    uint64_t t4;       // absolute TSC: match end
    uint64_t t5;       // absolute TSC: publish
    uint64_t order_id;
    uint64_t _pad;
};
static_assert(sizeof(FullLatencyRecord) == 64);

// SpikeEvent: 64 bytes, alignas(64). One per cache line.
// Captured with full engine-state snapshot when a spike is detected.
// Array of 100K events = 6.4 MB.
struct alignas(64) SpikeEvent {
    uint64_t order_id;
    uint64_t t0_absolute;           // absolute ingress TSC for correlation
    uint64_t total_latency_tsc;     // end-to-end duration in TSC ticks
    uint64_t queue_wait_tsc;        // queue component duration
    uint64_t match_latency_tsc;     // match component duration
    uint32_t queue_depth_at_spike;  // queue depth when spike occurred
    uint32_t best_bid_px;           // best bid price at spike time (ticks)
    uint32_t best_ask_px;           // best ask price at spike time (ticks)
    uint32_t batch_size;            // config parameter
    uint32_t node_pool_remaining;   // free nodes left - critical for ALLOCATOR_STALL
    uint32_t cancel_map_occupancy;  // CancelMap.size_ at spike time
    // 5*8 + 6*4 = 40 + 24 = 64 bytes. No pad needed.
};
static_assert(sizeof(SpikeEvent) == 64);
