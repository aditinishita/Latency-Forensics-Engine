#pragma once
#include "order.h"
#include "node_pool.h"
#include "cancel_map.h"
#include "latency_record.h"
#include <cstdint>
#include <algorithm>

static constexpr uint32_t MAX_LEVELS = 4096;

struct alignas(64) PriceLevel {
    OrderNode* head;
    OrderNode* tail;
    uint64_t   volume;
    uint32_t   order_count;
    uint32_t   _pad;
    char       padding[32];
};
static_assert(sizeof(PriceLevel) == 64);

enum class SweepPolicy {
    Canonical,
    ToxicDefense
};

struct FillResult {
    uint32_t fill_count;
    uint64_t total_fill_qty;
    PathTag  path_tag         = PathTag::UNKNOWN;
    uint8_t  levels_traversed = 0;
    bool     chunked          = false;
    bool     capped           = false;
};

class FIFOOrderBook {
public:
    PriceLevel bids_[MAX_LEVELS];
    PriceLevel asks_[MAX_LEVELS];
    uint32_t   best_bid_idx_;
    uint32_t   best_ask_idx_;
    uint32_t   min_price_;
    NodePool&  pool_;
    CancelMap& cancel_map_;

    uint64_t   ask_bits_[64];
    uint64_t   bid_bits_[64];
    uint64_t   ask_summary_bits_;
    uint64_t   bid_summary_bits_;

    FIFOOrderBook(NodePool& pool, CancelMap& cm, uint32_t min_p)
        : pool_(pool), cancel_map_(cm), min_price_(min_p)
    {
        best_bid_idx_ = 0;
        best_ask_idx_ = MAX_LEVELS - 1;
        ask_summary_bits_ = 0;
        bid_summary_bits_ = 0;
        for (uint32_t i = 0; i < 64; i++) { ask_bits_[i] = 0; bid_bits_[i] = 0; }
        for (uint32_t i = 0; i < MAX_LEVELS; i++) { bids_[i] = {}; asks_[i] = {}; }
    }

    inline uint32_t price_to_idx(uint32_t price) const { return price - min_price_; }
    uint32_t best_bid_price() const { return min_price_ + best_bid_idx_; }
    uint32_t best_ask_price() const { return min_price_ + best_ask_idx_; }

    void add_limit(const Order& o) {
        OrderNode* n = pool_.alloc();
        if (!n) return;
        n->order_id = o.id;
        n->qty      = o.quantity;
        n->next     = nullptr;

        uint32_t    idx = price_to_idx(o.price);
        PriceLevel& lv  = (o.side == 0) ? bids_[idx] : asks_[idx];

        if (!lv.head) { lv.head = lv.tail = n; }
        else          { lv.tail->next = n; lv.tail = n; }
        lv.volume += o.quantity;
        lv.order_count++;
        if (lv.order_count == 1) {
            uint32_t word_idx = idx / 64, bit_idx = idx % 64;
            if (o.side == 0) {
                bid_bits_[word_idx] |= (1ULL << bit_idx);
                bid_summary_bits_   |= (1ULL << word_idx);
            } else {
                ask_bits_[word_idx] |= (1ULL << bit_idx);
                ask_summary_bits_   |= (1ULL << word_idx);
            }
        }
        if (o.side == 0 && idx > best_bid_idx_) best_bid_idx_ = idx;
        if (o.side == 1 && idx < best_ask_idx_) best_ask_idx_ = idx;
        cancel_map_.insert({o.id, o.price, o.quantity, o.side});
    }











    FillResult match_canonical(const Order& o) {
        FillResult result     = {0, 0, PathTag::UNKNOWN, 0, false, false};
        uint32_t   remaining  = o.quantity;
        uint32_t   last_level = 0xFFFFFFFF;

        if (o.side == 0) {

            if (best_ask_idx_ >= MAX_LEVELS ||
                asks_[best_ask_idx_].head == nullptr ||
                price_to_idx(o.price) < best_ask_idx_) {
                result.path_tag = PathTag::LIMIT_ADD;
                add_limit(o);
                return result;
            }
            while (remaining > 0 &&
                   best_ask_idx_ < MAX_LEVELS &&
                   asks_[best_ask_idx_].head != nullptr &&
                   price_to_idx(o.price) >= best_ask_idx_)
            {
                if (best_ask_idx_ != last_level) {
                    if (result.levels_traversed < 255) result.levels_traversed++;
                    last_level = best_ask_idx_;
                }
                PriceLevel& lv = asks_[best_ask_idx_];


                OrderNode*  n  = lv.head;
                uint32_t filled = (n->qty <= remaining) ? n->qty : remaining;
                n->qty    -= filled;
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

                    if (lv.order_count == 0) {
                        uint32_t wi = best_ask_idx_ / 64, bi = best_ask_idx_ % 64;
                        ask_bits_[wi] &= ~(1ULL << bi);
                        if (ask_bits_[wi] == 0) ask_summary_bits_ &= ~(1ULL << wi);
                        recalc_best_ask();
                    }
                }
            }
        } else {

            if (best_bid_idx_ == 0 ||
                bids_[best_bid_idx_].head == nullptr ||
                price_to_idx(o.price) > best_bid_idx_) {
                result.path_tag = PathTag::LIMIT_ADD;
                add_limit(o);
                return result;
            }
            while (remaining > 0 &&
                   best_bid_idx_ > 0 &&
                   bids_[best_bid_idx_].head != nullptr &&
                   price_to_idx(o.price) <= best_bid_idx_)
            {
                if (best_bid_idx_ != last_level) {
                    if (result.levels_traversed < 255) result.levels_traversed++;
                    last_level = best_bid_idx_;
                }
                PriceLevel& lv = bids_[best_bid_idx_];


                OrderNode*  n  = lv.head;
                uint32_t filled = (n->qty <= remaining) ? n->qty : remaining;
                n->qty    -= filled;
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

                    if (lv.order_count == 0) {
                        uint32_t wi = best_bid_idx_ / 64, bi = best_bid_idx_ % 64;
                        bid_bits_[wi] &= ~(1ULL << bi);
                        if (bid_bits_[wi] == 0) bid_summary_bits_ &= ~(1ULL << wi);
                        recalc_best_bid();
                    }
                }
            }
        }


        if (result.fill_count == 0) {
            result.path_tag = PathTag::EMPTY_REJECT;
        } else if (remaining > 0) {
            add_limit({o.id, o.price, remaining, o.type, o.side});
            if (result.levels_traversed == 1) result.path_tag = PathTag::LIMIT_CROSS;
            else if (result.levels_traversed == 2) result.path_tag = PathTag::MARKET_SWEEP_2;
            else if (result.levels_traversed <= 5) result.path_tag = PathTag::MARKET_SWEEP_3_5;
            else if (result.levels_traversed <= 10) result.path_tag = PathTag::MARKET_SWEEP_6_10;
            else result.path_tag = PathTag::MARKET_SWEEP_10_PLUS;
        } else {
            if (result.levels_traversed <= 1) result.path_tag = PathTag::MARKET_SWEEP_1;
            else if (result.levels_traversed == 2) result.path_tag = PathTag::MARKET_SWEEP_2;
            else if (result.levels_traversed <= 5) result.path_tag = PathTag::MARKET_SWEEP_3_5;
            else if (result.levels_traversed <= 10) result.path_tag = PathTag::MARKET_SWEEP_6_10;
            else result.path_tag = PathTag::MARKET_SWEEP_10_PLUS;
        }
        return result;
    }








    FillResult match_toxic_defense(const Order& o) {
        FillResult result     = {0, 0, PathTag::UNKNOWN, 0, false, false};
        uint32_t   remaining  = o.quantity;
        uint32_t   last_level = 0xFFFFFFFF;
        OrderNode* garbage_head = nullptr;
        OrderNode* garbage_tail = nullptr;
        uint8_t    ticks_moved = 0;

        auto flush_garbage = [&]() {
            while (garbage_head) {
                cancel_map_.remove(garbage_head->order_id);
                OrderNode* next = garbage_head->next;
                pool_.free(garbage_head);
                garbage_head = next;
            }
            garbage_tail = nullptr;
        };

        if (o.side == 0) {
            uint32_t start_idx = best_ask_idx_;
            if (best_ask_idx_ >= MAX_LEVELS || asks_[best_ask_idx_].head == nullptr || price_to_idx(o.price) < best_ask_idx_) {
                result.path_tag = PathTag::LIMIT_ADD;
                add_limit(o);
                return result;
            }
            while (remaining > 0 && best_ask_idx_ < MAX_LEVELS && asks_[best_ask_idx_].head != nullptr && price_to_idx(o.price) >= best_ask_idx_) {
                ticks_moved = best_ask_idx_ - start_idx;
                if (result.levels_traversed > 20 || ticks_moved > 50) {
                    remaining = 0;
                    result.capped = true;
                    break;
                }

                if (best_ask_idx_ != last_level) {
                    if (result.levels_traversed < 255) result.levels_traversed++;
                    last_level = best_ask_idx_;

                    if (result.levels_traversed > 10 && result.levels_traversed % 4 == 0) {
                        flush_garbage();
                        result.chunked = true;
                    }
                }
                PriceLevel& lv = asks_[best_ask_idx_];

                if (result.levels_traversed >= 6 && remaining >= lv.volume) {
                    uint32_t vol = lv.volume;
                    remaining -= vol;
                    result.total_fill_qty += vol;
                    result.fill_count += lv.order_count;

                    if (!garbage_head) garbage_head = lv.head;
                    else garbage_tail->next = lv.head;
                    garbage_tail = lv.tail;
                    garbage_tail->next = nullptr;

                    lv.head = lv.tail = nullptr;
                    lv.volume = 0;
                    lv.order_count = 0;

                    uint32_t wi = best_ask_idx_ / 64, bi = best_ask_idx_ % 64;
                    ask_bits_[wi] &= ~(1ULL << bi);
                    if (ask_bits_[wi] == 0) ask_summary_bits_ &= ~(1ULL << wi);
                    recalc_best_ask();
                    continue;
                }

                OrderNode*  n  = lv.head;
                uint32_t filled = (n->qty <= remaining) ? n->qty : remaining;
                n->qty    -= filled;
                remaining -= filled;
                lv.volume -= filled;
                result.total_fill_qty += filled;
                result.fill_count++;

                if (n->qty == 0) {
                    lv.head = n->next;
                    if (!lv.head) lv.tail = nullptr;
                    lv.order_count--;

                    if (result.levels_traversed >= 6) {
                        if (!garbage_head) garbage_head = n;
                        else garbage_tail->next = n;
                        garbage_tail = n;
                        garbage_tail->next = nullptr;
                    } else {
                        cancel_map_.remove(n->order_id);
                        pool_.free(n);
                    }

                    if (lv.order_count == 0) {
                        uint32_t wi = best_ask_idx_ / 64, bi = best_ask_idx_ % 64;
                        ask_bits_[wi] &= ~(1ULL << bi);
                        if (ask_bits_[wi] == 0) ask_summary_bits_ &= ~(1ULL << wi);
                        recalc_best_ask();
                    }
                }
            }
        } else {
            uint32_t start_idx = best_bid_idx_;
            if (best_bid_idx_ == 0 || bids_[best_bid_idx_].head == nullptr || price_to_idx(o.price) > best_bid_idx_) {
                result.path_tag = PathTag::LIMIT_ADD;
                add_limit(o);
                return result;
            }
            while (remaining > 0 && best_bid_idx_ > 0 && bids_[best_bid_idx_].head != nullptr && price_to_idx(o.price) <= best_bid_idx_) {
                ticks_moved = start_idx - best_bid_idx_;
                if (result.levels_traversed > 20 || ticks_moved > 50) {
                    remaining = 0;
                    result.capped = true;
                    break;
                }

                if (best_bid_idx_ != last_level) {
                    if (result.levels_traversed < 255) result.levels_traversed++;
                    last_level = best_bid_idx_;

                    if (result.levels_traversed > 10 && result.levels_traversed % 4 == 0) {
                        flush_garbage();
                        result.chunked = true;
                    }
                }
                PriceLevel& lv = bids_[best_bid_idx_];

                if (result.levels_traversed >= 6 && remaining >= lv.volume) {
                    uint32_t vol = lv.volume;
                    remaining -= vol;
                    result.total_fill_qty += vol;
                    result.fill_count += lv.order_count;

                    if (!garbage_head) garbage_head = lv.head;
                    else garbage_tail->next = lv.head;
                    garbage_tail = lv.tail;
                    garbage_tail->next = nullptr;

                    lv.head = lv.tail = nullptr;
                    lv.volume = 0;
                    lv.order_count = 0;

                    uint32_t wi = best_bid_idx_ / 64, bi = best_bid_idx_ % 64;
                    bid_bits_[wi] &= ~(1ULL << bi);
                    if (bid_bits_[wi] == 0) bid_summary_bits_ &= ~(1ULL << wi);
                    recalc_best_bid();
                    continue;
                }

                OrderNode*  n  = lv.head;
                uint32_t filled = (n->qty <= remaining) ? n->qty : remaining;
                n->qty    -= filled;
                remaining -= filled;
                lv.volume -= filled;
                result.total_fill_qty += filled;
                result.fill_count++;

                if (n->qty == 0) {
                    lv.head = n->next;
                    if (!lv.head) lv.tail = nullptr;
                    lv.order_count--;

                    if (result.levels_traversed >= 6) {
                        if (!garbage_head) garbage_head = n;
                        else garbage_tail->next = n;
                        garbage_tail = n;
                        garbage_tail->next = nullptr;
                    } else {
                        cancel_map_.remove(n->order_id);
                        pool_.free(n);
                    }

                    if (lv.order_count == 0) {
                        uint32_t wi = best_bid_idx_ / 64, bi = best_bid_idx_ % 64;
                        bid_bits_[wi] &= ~(1ULL << bi);
                        if (bid_bits_[wi] == 0) bid_summary_bits_ &= ~(1ULL << wi);
                        recalc_best_bid();
                    }
                }
            }
        }

        flush_garbage();


        if (result.fill_count == 0) {
            result.path_tag = PathTag::EMPTY_REJECT;
        } else if (remaining > 0 && !result.capped) {
            add_limit({o.id, o.price, remaining, o.type, o.side});
            if (result.levels_traversed == 1) result.path_tag = PathTag::LIMIT_CROSS;
            else if (result.levels_traversed == 2) result.path_tag = PathTag::MARKET_SWEEP_2;
            else if (result.levels_traversed <= 5) result.path_tag = PathTag::MARKET_SWEEP_3_5;
            else if (result.levels_traversed <= 10) result.path_tag = PathTag::MARKET_SWEEP_6_10;
            else result.path_tag = PathTag::MARKET_SWEEP_10_PLUS;
        } else {
            if (result.levels_traversed <= 1) result.path_tag = PathTag::MARKET_SWEEP_1;
            else if (result.levels_traversed == 2) result.path_tag = PathTag::MARKET_SWEEP_2;
            else if (result.levels_traversed <= 5) result.path_tag = PathTag::MARKET_SWEEP_3_5;
            else if (result.levels_traversed <= 10) result.path_tag = PathTag::MARKET_SWEEP_6_10;
            else result.path_tag = PathTag::MARKET_SWEEP_10_PLUS;
        }
        return result;
    }


    PathTag cancel(const Order& o) {
        OrderRecord* rec = cancel_map_.lookup(o.id);
        if (!rec) return PathTag::CANCEL_MISS;

        uint32_t    idx = price_to_idx(rec->price);
        PriceLevel& lv  = (rec->side == 0) ? bids_[idx] : asks_[idx];

        OrderNode* prev = nullptr;
        OrderNode* cur  = lv.head;
        while (cur && cur->order_id != o.id) { prev = cur; cur = cur->next; }
        if (!cur) return PathTag::CANCEL_MISS;

        if (prev) prev->next = cur->next;
        else      lv.head    = cur->next;
        if (!lv.head) lv.tail = nullptr;

        lv.volume -= cur->qty;
        lv.order_count--;
        cancel_map_.remove(o.id);
        pool_.free(cur);

        if (lv.order_count == 0) {
            uint32_t wi = idx / 64, bi = idx % 64;
            if (rec->side == 0) {
                bid_bits_[wi] &= ~(1ULL << bi);
                if (bid_bits_[wi] == 0) bid_summary_bits_ &= ~(1ULL << wi);
                recalc_best_bid();
            } else {
                ask_bits_[wi] &= ~(1ULL << bi);
                if (ask_bits_[wi] == 0) ask_summary_bits_ &= ~(1ULL << wi);
                recalc_best_ask();
            }
        }
        return PathTag::CANCEL_HIT;
    }

    void recalc_best_ask() {
        if (ask_summary_bits_ == 0) { best_ask_idx_ = MAX_LEVELS - 1; return; }
        uint32_t w = __builtin_ctzll(ask_summary_bits_);
        best_ask_idx_ = w * 64 + __builtin_ctzll(ask_bits_[w]);
    }

    void recalc_best_bid() {
        if (bid_summary_bits_ == 0) { best_bid_idx_ = 0; return; }
        uint32_t w = 63 - __builtin_clzll(bid_summary_bits_);
        best_bid_idx_ = w * 64 + (63 - __builtin_clzll(bid_bits_[w]));
    }
};
