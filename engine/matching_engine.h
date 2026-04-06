#pragma once
#include "core/order_book.h"
#include "core/probe.h"
#include "core/ring_buffer.h"
#include "core/timing.h"
#include <cstdint>
#include <type_traits>

struct RunStats {
    uint64_t total_tsc;         // total TSC ticks for the whole run
    uint32_t orders_processed;  // should equal num_orders_ at end
    uint32_t spike_count;       // spikes captured by RecordingProbe
    uint32_t fills_dropped;     // fill records dropped (ring full)
};

// MatchingEngine<Probe>: top-level engine template.
// Owns all data structures. run() is the entire hot path.
// Templated on Probe for zero-overhead dual-mode execution.
template<typename Probe>
class MatchingEngine {
public:
    NodePool   pool_;
    CancelMap  cancel_map_;
    // FIFOOrderBook needs references to pool_ and cancel_map_; use placement new in init()
    alignas(alignof(FIFOOrderBook)) char book_storage_[sizeof(FIFOOrderBook)];
    FIFOOrderBook* book_;
    Probe      probe_;
    RingBuffer<FillRecord, 65536> fill_ring_;

    double   tsc_ghz_;
    uint64_t spike_threshold_tsc_;
    uint32_t num_orders_;
    uint32_t fills_dropped_;

    PackedLatencyRecord* records_;  // non-owned
    SpikeEvent*          spikes_;   // non-owned

    void init(uint32_t num_orders, double cancel_ratio,
              double tsc_ghz, uint64_t spike_thresh,
              PackedLatencyRecord* recs, SpikeEvent* spk,
              uint32_t min_price = 8500)
    {
        num_orders_          = num_orders;
        tsc_ghz_             = tsc_ghz;
        spike_threshold_tsc_ = spike_thresh;
        records_             = recs;
        spikes_              = spk;
        fills_dropped_       = 0;

        uint32_t pool_cap = num_orders;
        pool_.init(pool_cap);

        // CancelMap capacity: next power-of-2 >= num_orders * cancel_ratio * 3
        uint32_t map_cap = 1;
        while (map_cap < (uint32_t)(num_orders * cancel_ratio * 3 + 1))
            map_cap <<= 1;
        // Minimum 4096 slots
        if (map_cap < 4096) map_cap = 4096;
        cancel_map_.init(map_cap);

        // Construct FIFOOrderBook in place
        book_ = new (book_storage_) FIFOOrderBook(pool_, cancel_map_, min_price);

        if constexpr (!std::is_same_v<Probe, NullProbe>) {
            probe_.init(recs, spk, spike_thresh);
        }
    }

    RunStats run(const Order* orders) {
        uint64_t t_start = tsc_now();

        for (uint32_t i = 0; i < num_orders_; i++) {
            const Order& o = orders[i];
            probe_.on_ingress(i);
            probe_.on_queue_enter(i);
            probe_.on_queue_exit(i);
            probe_.on_match_start(i);

            FillResult fr = {};
            if (o.type == 1) {
                book_->cancel(o);
            } else {
                fr = book_->match(o);
            }

            probe_.on_match_end(i);

            for (uint32_t f = 0; f < fr.fill_count; f++) {
                // timestamp_tsc = i (order index) makes fills deterministic for SHA-256 verification.
                // Real wall-clock TSC would differ across runs and break the hash comparison.
                FillRecord rec{o.id, 0, book_->best_ask_price(), (uint32_t)(fr.total_fill_qty), i};
                if (!fill_ring_.push(rec)) fills_dropped_++;
            }

            probe_.on_publish(i, 0,
                              book_->best_bid_price(),
                              book_->best_ask_price(),
                              pool_.remaining());
        }

        uint64_t t_end = tsc_now();

        RunStats s{};
        s.total_tsc        = t_end - t_start;
        s.orders_processed = num_orders_;
        s.fills_dropped    = fills_dropped_;

        if constexpr (!std::is_same_v<Probe, NullProbe>) {
            s.spike_count = probe_.spike_count_;
        }

        return s;
    }

    void destroy() {
        book_->~FIFOOrderBook();
        pool_.destroy();
        cancel_map_.destroy();
    }
};
