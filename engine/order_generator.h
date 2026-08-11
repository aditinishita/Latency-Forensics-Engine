#pragma once
#include "core/order.h"
#include "market_regime.h"
#include <cstdint>
#include <cmath>
#include <cstring>














class OrderGenerator {
public:
    uint64_t state_[2];
    uint64_t seed_;
    double   cancel_ratio_;
    double   price_stddev_;
    uint32_t mid_price_;
    uint64_t order_id_ctr_;


    MarketRegime current_regime_;
    bool         regime_fixed_;
    uint64_t     regime_stats_[(int)MarketRegime::REGIME_COUNT] = {};

    void init(uint64_t seed, double cancel_ratio, double price_stddev,
              uint32_t mid_price, const char* regime_mode = "normal")
    {
        seed_          = seed;
        cancel_ratio_  = cancel_ratio;
        price_stddev_  = price_stddev;
        mid_price_     = mid_price;
        order_id_ctr_  = 1;
        state_[0]      = seed;
        state_[1]      = seed ^ 0xDEADBEEFCAFEBABEULL;
        memset(regime_stats_, 0, sizeof(regime_stats_));

        regime_fixed_ = false;
        if (!regime_mode || strcmp(regime_mode, "normal") == 0) {
            current_regime_ = MarketRegime::NORMAL;
            regime_fixed_   = true;
        } else if (strcmp(regime_mode, "mixed") == 0) {
            current_regime_ = MarketRegime::NORMAL;
        } else if (strcmp(regime_mode, "adversarial") == 0) {
            current_regime_ = MarketRegime::TOXIC_SWEEP;
        } else if (strcmp(regime_mode, "flash_crash") == 0) {
            current_regime_ = MarketRegime::FLASH_CRASH;
            regime_fixed_   = true;
        } else if (strcmp(regime_mode, "drought") == 0) {
            current_regime_ = MarketRegime::LIQUIDITY_DROUGHT;
            regime_fixed_   = true;
        } else if (strcmp(regime_mode, "quote_stuffing") == 0) {
            current_regime_ = MarketRegime::QUOTE_STUFFING;
            regime_fixed_   = true;
        } else if (strcmp(regime_mode, "toxic_sweep") == 0) {
            current_regime_ = MarketRegime::TOXIC_SWEEP;
            regime_fixed_   = true;
        } else if (strcmp(regime_mode, "cancel_storm") == 0) {
            current_regime_ = MarketRegime::CANCEL_STORM;
            regime_fixed_   = true;
        } else if (strcmp(regime_mode, "opening_burst") == 0) {
            current_regime_ = MarketRegime::OPENING_BURST;
            regime_fixed_   = true;
        } else {

            current_regime_ = MarketRegime::NORMAL;
            regime_fixed_   = true;
        }
    }


    uint64_t next_u64() {
        uint64_t s0 = state_[0];
        uint64_t s1 = state_[1];
        state_[0]   = s1;
        s0         ^= s0 << 23;
        state_[1]   = s0 ^ s1 ^ (s0 >> 17) ^ (s1 >> 26);
        return state_[1] + s1;
    }

    double next_double() {
        return (next_u64() >> 11) * (1.0 / 9007199254740992.0);
    }


    double next_normal(double sigma) {
        double u1 = next_double();
        double u2 = next_double();
        return sqrt(-2.0 * log(u1 + 1e-9)) * cos(2.0 * 3.14159265358979 * u2) * sigma;
    }


    void maybe_transition() {
        if (regime_fixed_) return;
        RegimeParams p = regime_params(current_regime_);
        if (next_double() < p.transition_prob) {
            uint32_t roll = (uint32_t)(next_u64() % 100);
            current_regime_ = regime_transition(current_regime_, roll);
        }
    }



    uint32_t generate_one(Order* out, uint32_t budget) {
        if (budget == 0) return 0;

        maybe_transition();
        regime_stats_[(int)current_regime_]++;

        RegimeParams p = regime_params(current_regime_);


        uint32_t burst = p.burst_repeat;
        if (burst > 1 && budget >= burst) {
            for (uint32_t b = 0; b < burst - 1 && b < budget - 1; b++) {

                double   pr  = next_double();
                uint32_t px  = mid_price_ + (pr < 0.5 ? -200 : 200);
                uint8_t  side = (uint8_t)(next_u64() & 1);
                uint32_t qty  = 1;
                out[b] = {order_id_ctr_++, px, qty, side, 0, 0};
            }

            uint64_t target = order_id_ctr_ - 1;
            out[burst - 1] = {target, 0, 0, 0, 1, 0};
            return burst;
        }


        double r = next_double();
        bool is_cancel = (r < p.cancel_ratio) && (order_id_ctr_ > 10);
        if (is_cancel) {
            uint64_t target;
            if (p.cancel_recent_bias && order_id_ctr_ > 100) {

                uint64_t pool = (order_id_ctr_ - 1) / 5;
                target = (order_id_ctr_ - 1) - (next_u64() % (pool + 1));
                if (target < 1) target = 1;
            } else {
                target = (next_u64() % (order_id_ctr_ - 1)) + 1;
            }
            out[0] = {target, 0, 0, 0, 1, 0};
            return 1;
        }


        double sigma = price_stddev_ * p.price_stddev_scale;
        double z;
        if (p.price_cluster_sigma > 0.0) {
            z = next_normal(p.price_cluster_sigma);
        } else {
            z = next_normal(sigma);
        }
        z += p.price_bias;

        int32_t  dp   = (int32_t)z;
        uint32_t px   = (uint32_t)((int32_t)mid_price_ + dp);
        if (px < 100) px = 100;
        if (px > 99900) px = 99900;


        uint8_t side;
        if (p.price_bias < -10.0) {
            side = (next_double() < 0.80) ? 1 : 0;
        } else {
            side = (next_u64() & 1) ? 1 : 0;
        }


        uint32_t base_qty = 1 + (uint32_t)(next_u64() % 100);
        uint32_t qty = (uint32_t)(base_qty * p.qty_scale);
        if (p.qty_spike_min > 0 && next_double() < 0.03) {
            qty = p.qty_spike_min + (uint32_t)(next_u64() % p.qty_spike_min);
        }
        if (qty < 1) qty = 1;


        if (next_double() < 0.001) {
            qty = 20000;
        }

        if (next_double() < 0.001) {
            px = (uint32_t)(mid_price_ * 1.15);
        }

        out[0] = {order_id_ctr_++, px, qty, side, 0, 0};
        return 1;
    }

    void generate(Order* out, uint32_t n) {
        uint32_t written = 0;
        while (written < n) {
            uint32_t budget = n - written;
            RegimeParams p  = regime_params(current_regime_);
            uint32_t burst  = p.burst_repeat > 1 ? p.burst_repeat : 1;
            uint32_t slots  = (burst > budget) ? budget : burst;
            written += generate_one(out + written, slots);
        }
    }


    void print_regime_stats(uint64_t total) const {
        printf("\n=== REGIME DISTRIBUTION ===\n");
        for (int r = 0; r < (int)MarketRegime::REGIME_COUNT; r++) {
            if (regime_stats_[r] == 0) continue;
            double pct = total > 0 ? 100.0 * regime_stats_[r] / total : 0.0;
            printf("  %-22s  %8llu  (%5.1f%%)\n",
                regime_name((MarketRegime)r),
                (unsigned long long)regime_stats_[r], pct);
        }
    }
};
