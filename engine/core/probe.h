#pragma once
#include "timing.h"
#include "latency_record.h"
#include <cstdint>




struct NullProbe {
    __attribute__((always_inline)) void on_ingress(size_t) noexcept {}
    __attribute__((always_inline)) void on_queue_enter(size_t) noexcept {}
    __attribute__((always_inline)) void on_queue_exit(size_t) noexcept {}
    __attribute__((always_inline)) void on_match_start(size_t) noexcept {}
    __attribute__((always_inline)) void on_match_end(size_t) noexcept {}
    __attribute__((always_inline)) void on_publish(size_t, uint32_t, uint32_t, uint32_t, uint32_t) noexcept {}
};
static_assert(sizeof(NullProbe) == 1);



class RecordingProbe {
public:
    PackedLatencyRecord* records_;
    SpikeEvent*          spikes_;
    uint32_t             spike_count_;
    uint64_t             spike_threshold_tsc_;
    uint64_t             t0_, t1_, t2_, t3_, t4_;

    void init(PackedLatencyRecord* recs, SpikeEvent* spikes, uint64_t threshold_tsc) {
        records_             = recs;
        spikes_              = spikes;
        spike_count_         = 0;
        spike_threshold_tsc_ = threshold_tsc;
    }

    __attribute__((always_inline)) void on_ingress(size_t) noexcept      { t0_ = tsc_now(); }
    __attribute__((always_inline)) void on_queue_enter(size_t) noexcept  { t1_ = tsc_now(); }
    __attribute__((always_inline)) void on_queue_exit(size_t) noexcept   { t2_ = tsc_now(); }
    __attribute__((always_inline)) void on_match_start(size_t) noexcept  { t3_ = tsc_now(); }
    __attribute__((always_inline)) void on_match_end(size_t) noexcept    { t4_ = tsc_now(); }

    __attribute__((always_inline))
    void on_publish(size_t i, uint32_t qdepth, uint32_t bid,
                    uint32_t ask, uint32_t pool_rem) noexcept {
        uint64_t t5 = tsc_now();
        records_[i] = {
            (uint32_t)(t1_ - t0_),
            (uint32_t)(t2_ - t1_),
            (uint32_t)(t4_ - t3_),
            (uint32_t)(t5  - t4_)
        };

        if ((i & 7) == 0) {
            uint64_t total = t5 - t0_;
            if (total > spike_threshold_tsc_) {
                SpikeEvent& e         = spikes_[spike_count_++];
                e.order_id            = i;
                e.t0_absolute         = t0_;
                e.total_latency_tsc   = total;
                e.queue_wait_tsc      = t2_ - t1_;
                e.match_latency_tsc   = t4_ - t3_;
                e.queue_depth_at_spike = qdepth;
                e.best_bid_px         = bid;
                e.best_ask_px         = ask;
                e.node_pool_remaining = pool_rem;
                e.cancel_map_occupancy = 0;
                e.batch_size          = 1;
            }
        }
    }
};
