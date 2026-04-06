#pragma once
#include "order.h"
#include "node_pool.h"
#include "cancel_map.h"
#include <cstdint>
#include <algorithm>

static constexpr uint32_t MAX_LEVELS = 4096;

// PriceLevel: 32 bytes, alignas(32).
// Two per cache line. Best bid and bid-1 tick are co-resident.
struct alignas(32) PriceLevel {
    OrderNode* head;        // first order at this price (FIFO front)
    OrderNode* tail;        // last order at this price (FIFO back)
    uint64_t   volume;      // aggregate resting quantity
    uint32_t   order_count; // number of resting orders; 0 = level empty
    uint32_t   _pad;        // explicit padding to 32 bytes
};
static_assert(sizeof(PriceLevel) == 32);

struct FillResult {
    uint32_t fill_count;
    uint64_t total_fill_qty;
};

// FIFOOrderBook: price-indexed flat array book with FIFO per level.
// bids_[] and asks_[] are indexed by (price - min_price_).
// 4096 levels * 32 bytes = 128 KB per side; fits in L2.
class FIFOOrderBook {
public:
    PriceLevel bids_[MAX_LEVELS];
    PriceLevel asks_[MAX_LEVELS];
    uint32_t   best_bid_idx_;  // current best buy price index
    uint32_t   best_ask_idx_;  // current best sell price index
    uint32_t   min_price_;     // minimum price tick, offset for array indexing
    NodePool&  pool_;
    CancelMap& cancel_map_;

    FIFOOrderBook(NodePool& pool, CancelMap& cm, uint32_t min_p)
        : pool_(pool), cancel_map_(cm), min_price_(min_p)
    {
        best_bid_idx_ = 0;
        best_ask_idx_ = MAX_LEVELS - 1;
        for (uint32_t i = 0; i < MAX_LEVELS; i++) {
            bids_[i] = {};
            asks_[i] = {};
        }
    }

    inline uint32_t price_to_idx(uint32_t price) const {
        return price - min_price_;
    }

    uint32_t best_bid_price() const { return min_price_ + best_bid_idx_; }
    uint32_t best_ask_price() const { return min_price_ + best_ask_idx_; }

    void add_limit(const Order& o) {
        OrderNode* n = pool_.alloc();
        if (!n) return;  // pool exhausted --- silent drop
        n->order_id = o.id;
        n->qty      = o.quantity;
        n->next     = nullptr;

        uint32_t   idx = price_to_idx(o.price);
        PriceLevel& lv = (o.side == 0) ? bids_[idx] : asks_[idx];

        if (!lv.head) {
            lv.head = lv.tail = n;
        } else {
            lv.tail->next = n;
            lv.tail       = n;
        }
        lv.volume += o.quantity;
        lv.order_count++;

        if (o.side == 0 && idx > best_bid_idx_) best_bid_idx_ = idx;
        if (o.side == 1 && idx < best_ask_idx_) best_ask_idx_ = idx;

        cancel_map_.insert({o.id, o.price, o.quantity, o.side});
    }

    FillResult match(const Order& o) {
        FillResult result   = {0, 0};
        uint32_t   remaining = o.quantity;

        if (o.side == 0) {
            // BUY: consume asks
            while (remaining > 0 &&
                   best_ask_idx_ < MAX_LEVELS &&
                   asks_[best_ask_idx_].head != nullptr &&
                   price_to_idx(o.price) >= best_ask_idx_)
            {
                PriceLevel& lv = asks_[best_ask_idx_];
                OrderNode*  n  = lv.head;
                uint32_t filled = (n->qty <= remaining) ? n->qty : remaining;
                n->qty   -= filled;
                remaining -= filled;
                lv.volume -= filled;
                result.total_fill_qty += filled;
                result.fill_count++;

                if (n->qty == 0) {
                    lv.head = n->next;
                    if (!lv.head) lv.tail = nullptr;
                    lv.order_count--;
                    cancel_map_.remove(n->order_id);
                    pool_.free(n);
                    if (lv.order_count == 0) recalc_best_ask();
                }
            }
        } else {
            // SELL: consume bids
            while (remaining > 0 &&
                   best_bid_idx_ > 0 &&
                   bids_[best_bid_idx_].head != nullptr &&
                   price_to_idx(o.price) <= best_bid_idx_)
            {
                PriceLevel& lv = bids_[best_bid_idx_];
                OrderNode*  n  = lv.head;
                uint32_t filled = (n->qty <= remaining) ? n->qty : remaining;
                n->qty   -= filled;
                remaining -= filled;
                lv.volume -= filled;
                result.total_fill_qty += filled;
                result.fill_count++;

                if (n->qty == 0) {
                    lv.head = n->next;
                    if (!lv.head) lv.tail = nullptr;
                    lv.order_count--;
                    cancel_map_.remove(n->order_id);
                    pool_.free(n);
                    if (lv.order_count == 0) recalc_best_bid();
                }
            }
        }

        if (remaining > 0) add_limit(o);  // rest unfilled qty
        return result;
    }

    void cancel(const Order& o) {
        OrderRecord* rec = cancel_map_.lookup(o.id);
        if (!rec) return;  // already filled or not found

        uint32_t   idx = price_to_idx(rec->price);
        PriceLevel& lv = (rec->side == 0) ? bids_[idx] : asks_[idx];

        OrderNode* prev = nullptr;
        OrderNode* cur  = lv.head;
        while (cur && cur->order_id != o.id) {
            prev = cur;
            cur  = cur->next;
        }
        if (!cur) return;

        if (prev) prev->next = cur->next;
        else      lv.head    = cur->next;
        if (!lv.head) lv.tail = nullptr;

        lv.volume -= cur->qty;
        lv.order_count--;
        cancel_map_.remove(o.id);
        pool_.free(cur);

        if (lv.order_count == 0) {
            if (rec->side == 0) recalc_best_bid();
            else                recalc_best_ask();
        }
    }

    // WARNING: O(MAX_LEVELS) worst case sweep. Primary source of MATCH_PATHOLOGY spikes.
    void recalc_best_ask() {
        while (best_ask_idx_ < MAX_LEVELS && asks_[best_ask_idx_].order_count == 0)
            best_ask_idx_++;
    }

    void recalc_best_bid() {
        while (best_bid_idx_ > 0 && bids_[best_bid_idx_].order_count == 0)
            best_bid_idx_--;
    }
};
