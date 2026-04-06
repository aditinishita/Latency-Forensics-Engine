#pragma once
#include "core/order.h"
#include <cstdint>
#include <cmath>

// OrderGenerator: deterministic synthetic order stream.
// Uses xorshift128+ PRNG with fixed seed.
// Same seed = identical order sequence = identical fills.
// All orders generated before run loop begins. No generation during the loop.
class OrderGenerator {
public:
    uint64_t state_[2];       // xorshift128+ PRNG state
    uint64_t seed_;
    double   cancel_ratio_;   // fraction of orders that are cancel type
    double   price_stddev_;   // normal distribution sigma in ticks
    uint32_t mid_price_;      // centre of price distribution
    uint64_t order_id_ctr_;   // starts at 1, increments for each limit order

    void init(uint64_t seed, double cancel_ratio, double price_stddev, uint32_t mid_price) {
        seed_          = seed;
        cancel_ratio_  = cancel_ratio;
        price_stddev_  = price_stddev;
        mid_price_     = mid_price;
        order_id_ctr_  = 1;
        state_[0]      = seed;
        state_[1]      = seed ^ 0xDEADBEEFCAFEBABEULL;
    }

    // xorshift128+: fast, period 2^128-1
    uint64_t next_u64() {
        uint64_t s0 = state_[0];
        uint64_t s1 = state_[1];
        state_[0]   = s1;
        s0         ^= s0 << 23;
        state_[1]   = s0 ^ s1 ^ (s0 >> 17) ^ (s1 >> 26);
        return state_[1] + s1;
    }

    // Convert next_u64() to [0.0, 1.0) uniform double
    double next_double() {
        return (next_u64() >> 11) * (1.0 / 9007199254740992.0);
    }

    void generate(Order* out, uint32_t n) {
        for (uint32_t i = 0; i < n; i++) {
            double r = next_double();
            if (r < cancel_ratio_ && order_id_ctr_ > 10) {
                // Cancel order: target a previously generated order
                uint64_t target = (next_u64() % (order_id_ctr_ - 1)) + 1;
                out[i] = {target, 0, 0, 0, 1, 0};
            } else {
                // Limit order: price from normal distribution (Box-Muller)
                double u1 = next_double();
                double u2 = next_double();
                double z  = sqrt(-2.0 * log(u1 + 1e-9)) * cos(2.0 * 3.14159265358979 * u2);
                int32_t  dp  = (int32_t)(z * price_stddev_);
                uint32_t px  = (uint32_t)((int32_t)mid_price_ + dp);
                if (px < 100) px = 100;
                uint8_t  side = (next_u64() & 1) ? 1 : 0;
                uint32_t qty  = 1 + (uint32_t)(next_u64() % 100);
                out[i] = {order_id_ctr_++, px, qty, side, 0, 0};
            }
        }
    }
};
