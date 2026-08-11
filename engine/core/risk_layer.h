#pragma once
#include "../risk/BranchHints.hpp"
#include "order.h"
#include "order_book.h"
#include <cstdint>
#include <atomic>
#include <cmath>
#include <cstdio>

















enum class RiskAction : uint8_t {
    PASS     = 0,
    REJECT   = 1,
    KILL_ALL = 2,
};

struct RiskCheckResult {
    RiskAction action   = RiskAction::PASS;
    const char* reason  = nullptr;
};

struct RiskConfig {
    bool     enabled            = false;





    uint32_t max_order_size     = 10000;
    double   fat_finger_pct     = 0.10;


    uint64_t max_notional       = 500000000ULL;


    bool     stp_enabled        = false;


    uint32_t collar_ticks       = 100;


    uint32_t auction_window     = 10;
    double   auction_lvl_thresh = 5.0;
};

struct RiskTelemetry {
    uint64_t orders_checked   = 0;
    uint64_t kill_rejects     = 0;
    uint64_t fat_finger_rejects = 0;
    uint64_t notional_rejects = 0;
    uint64_t stp_rejects      = 0;
    uint64_t collar_rejects   = 0;
    uint64_t auction_halts    = 0;
    uint64_t total_rejects    = 0;

    void print() const {
        if (total_rejects == 0) return;
        printf("\n=== RISK TELEMETRY ===\n");
        printf("  Orders checked     : %llu\n", (unsigned long long)orders_checked);
        printf("  Kill switch        : %llu\n", (unsigned long long)kill_rejects);
        printf("  Fat finger         : %llu\n", (unsigned long long)fat_finger_rejects);
        printf("  Max notional       : %llu\n", (unsigned long long)notional_rejects);
        printf("  STP                : %llu\n", (unsigned long long)stp_rejects);
        printf("  Price collar       : %llu\n", (unsigned long long)collar_rejects);
        printf("  Auction halts      : %llu\n", (unsigned long long)auction_halts);
        printf("  Total rejects      : %llu  (%.2f%%)\n",
            (unsigned long long)total_rejects,
            orders_checked > 0 ? 100.0 * total_rejects / orders_checked : 0.0);
    }
};

class RiskLayer {
public:
    RiskConfig    cfg_;
    RiskTelemetry telem_;


    alignas(64) std::atomic<bool> kill_switch_{false};


    uint32_t sweep_window_[64] = {};
    uint32_t sweep_write_pos_  = 0;
    uint32_t sweep_window_sum_ = 0;
    uint32_t sweep_window_count_ = 0;


    uint32_t last_mid_price_   = 10000;

    void init(const RiskConfig& cfg) {
        cfg_   = cfg;
        telem_ = {};
        kill_switch_.store(false, std::memory_order_relaxed);
        sweep_write_pos_   = 0;
        sweep_window_sum_  = 0;
        sweep_window_count_= 0;
        for (auto& v : sweep_window_) v = 0;
    }


    void record_sweep(uint32_t levels_crossed) {
        uint32_t old = sweep_window_[sweep_write_pos_ % 64];
        sweep_window_sum_ -= old;
        sweep_window_[sweep_write_pos_ % 64] = levels_crossed;
        sweep_window_sum_ += levels_crossed;
        sweep_write_pos_++;
        if (sweep_window_count_ < 64) sweep_window_count_++;
    }

    RiskCheckResult check(const Order& o, const FIFOOrderBook& book) {
        if (likely(!cfg_.enabled)) return {RiskAction::PASS, nullptr};

        telem_.orders_checked++;


        if (unlikely(kill_switch_.load(std::memory_order_relaxed))) {
            telem_.kill_rejects++;
            telem_.total_rejects++;
            return {RiskAction::KILL_ALL, "kill_switch"};
        }


        bool is_cancel = (o.type == 1);

        if (!is_cancel) {

            if (unlikely(o.quantity > cfg_.max_order_size)) {
                telem_.fat_finger_rejects++;
                telem_.total_rejects++;
                return {RiskAction::REJECT, "fat_finger_qty"};
            }


            if (last_mid_price_ > 0) {
                double dev = std::fabs((double)o.price - (double)last_mid_price_)
                             / (double)last_mid_price_;
                if (unlikely(dev > cfg_.fat_finger_pct)) {
                    telem_.fat_finger_rejects++;
                    telem_.total_rejects++;
                    return {RiskAction::REJECT, "fat_finger_price"};
                }
            }


            uint64_t notional = (uint64_t)o.quantity * o.price;
            if (unlikely(notional > cfg_.max_notional)) {
                telem_.notional_rejects++;
                telem_.total_rejects++;
                return {RiskAction::REJECT, "max_notional"};
            }


























            if (o.side == 0) {

                if (book.best_ask_idx_ < MAX_LEVELS) {

                    if (unlikely(o.price > book.best_ask_price() + cfg_.collar_ticks)) {
                        telem_.collar_rejects++;
                        telem_.total_rejects++;
                        return {RiskAction::REJECT, "price_collar"};
                    }
                }
            } else {

                if (book.best_bid_idx_ > 0) {
                    if (unlikely(book.best_bid_price() > cfg_.collar_ticks &&
                        o.price + cfg_.collar_ticks < book.best_bid_price())) {
                        telem_.collar_rejects++;
                        telem_.total_rejects++;
                        return {RiskAction::REJECT, "price_collar"};
                    }
                }
            }


            if (sweep_window_count_ >= cfg_.auction_window) {
                double avg = (double)sweep_window_sum_ / sweep_window_count_;
                if (unlikely(avg > cfg_.auction_lvl_thresh)) {
                    telem_.auction_halts++;
                    telem_.total_rejects++;
                    return {RiskAction::REJECT, "auction_halt"};
                }
            }
        }

        return {RiskAction::PASS, nullptr};
    }
};
