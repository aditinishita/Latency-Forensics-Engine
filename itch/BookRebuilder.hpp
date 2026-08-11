#pragma once
#include "../engine/core/cancel_map.h"
#include "../engine/core/node_pool.h"
#include "../engine/core/order_book.h"
#include "ITCHParser.hpp"
#include <cstdint>
#include <limits>
#include <vector>

namespace itch {

struct RebuildStats {
    uint64_t events = 0;
    uint64_t adds = 0;
    uint64_t modifies = 0;
    uint64_t cancels = 0;
    uint64_t executions = 0;
    uint64_t trades = 0;
    uint64_t skipped = 0;
};

class BookRebuilder {
public:
    BookRebuilder(NodePool& pool, CancelMap& cancel_map, uint32_t min_price)
        : book_(pool, cancel_map, min_price), min_price_(min_price) {}

    const FIFOOrderBook& book() const { return book_; }
    FIFOOrderBook& book() { return book_; }
    const RebuildStats& stats() const { return stats_; }

    void reserve_order_capacity(uint64_t max_orders) {
        uint64_t cap = 1;
        while (cap < max_orders * 2) cap <<= 1;
        live_orders_.assign(static_cast<size_t>(cap), {});
        live_mask_ = cap - 1;
    }

    FillResult apply(const ITCHMessage& msg) {
        stats_.events++;
        switch (msg.type) {
            case MessageType::AddOrder: {
                stats_.adds++;
                Order order = parser_.to_order(msg, min_price_);
                upsert(order);
                book_.add_limit(order);
                return {};
            }
            case MessageType::Modify: {
                stats_.modifies++;
                Order* found = lookup(msg.order_ref);
                if (!found) {
                    stats_.skipped++;
                    return {};
                }
                Order old = *found;
                old.type = 1;
                book_.cancel(old);
                remove(msg.order_ref);

                ITCHMessage replacement = msg;
                replacement.order_ref = msg.executed_order_ref;
                if (replacement.price == 0) replacement.price = old.price;
                replacement.side = old.side;
                Order next = parser_.to_order(replacement, min_price_);
                upsert(next);
                book_.add_limit(next);
                return {};
            }
            case MessageType::Cancel: {
                stats_.cancels++;
                reduce_or_remove(msg.order_ref, msg.quantity);
                return {};
            }
            case MessageType::Execute:
                stats_.executions++;
                return synthetic_match(msg);
            case MessageType::Trade:
                stats_.trades++;
                return book_.match_canonical(parser_.to_order(msg));
            default:
                stats_.skipped++;
                return {};
        }
    }

private:
    FillResult synthetic_match(const ITCHMessage& msg) {
        FillResult result{};
        reduce_or_remove(msg.order_ref, msg.quantity);
        result.fill_count = 1;
        result.total_fill_qty = msg.quantity;
        result.path_tag = PathTag::LIMIT_CROSS;
        return result;
    }

    void reduce_or_remove(uint64_t order_ref, uint32_t quantity) {
        Order* found = lookup(order_ref);
        if (!found) {
            stats_.skipped++;
            return;
        }

        Order current = *found;
        current.type = 1;
        book_.cancel(current);

        const bool full_remove = quantity == 0 || quantity >= found->quantity;
        if (full_remove) {
            remove(order_ref);
            return;
        }

        Order residual = *found;
        residual.quantity -= quantity;
        upsert(residual);
        book_.add_limit(residual);
    }

    struct L3Slot {
        uint64_t key = 0;
        Order order{};
        bool occupied = false;
        bool tombstone = false;
    };

    uint64_t slot_for(uint64_t order_ref) const {
        return (order_ref * 11400714819323198485ull) & live_mask_;
    }

    Order* lookup(uint64_t order_ref) {
        if (live_orders_.empty()) return nullptr;
        uint64_t idx = slot_for(order_ref);
        for (uint64_t probe = 0; probe <= live_mask_; ++probe) {
            L3Slot& slot = live_orders_[static_cast<size_t>((idx + probe) & live_mask_)];
            if (!slot.occupied && !slot.tombstone) return nullptr;
            if (slot.occupied && slot.key == order_ref) return &slot.order;
        }
        return nullptr;
    }

    void upsert(const Order& order) {
        if (live_orders_.empty()) reserve_order_capacity(1024);
        uint64_t idx = slot_for(order.id);
        uint64_t first_tombstone = std::numeric_limits<uint64_t>::max();
        for (uint64_t probe = 0; probe <= live_mask_; ++probe) {
            uint64_t pos = (idx + probe) & live_mask_;
            L3Slot& slot = live_orders_[static_cast<size_t>(pos)];
            if (slot.occupied && slot.key == order.id) {
                slot.order = order;
                return;
            }
            if (!slot.occupied && slot.tombstone && first_tombstone == std::numeric_limits<uint64_t>::max()) first_tombstone = pos;
            if (!slot.occupied && !slot.tombstone) {
                L3Slot& target = first_tombstone == std::numeric_limits<uint64_t>::max() ? slot : live_orders_[static_cast<size_t>(first_tombstone)];
                target.key = order.id;
                target.order = order;
                target.occupied = true;
                target.tombstone = false;
                return;
            }
        }
        stats_.skipped++;
    }

    void remove(uint64_t order_ref) {
        if (live_orders_.empty()) return;
        uint64_t idx = slot_for(order_ref);
        for (uint64_t probe = 0; probe <= live_mask_; ++probe) {
            L3Slot& slot = live_orders_[static_cast<size_t>((idx + probe) & live_mask_)];
            if (!slot.occupied && !slot.tombstone) return;
            if (slot.occupied && slot.key == order_ref) {
                slot.occupied = false;
                slot.tombstone = true;
                return;
            }
        }
    }

    FIFOOrderBook book_;
    ITCHParser parser_;
    RebuildStats stats_;
    uint32_t min_price_;
    uint64_t live_mask_ = 0;
    std::vector<L3Slot> live_orders_;
};

}
