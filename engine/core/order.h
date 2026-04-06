#pragma once
#include <cstdint>
#include <type_traits>

// Order: POD, trivially copyable. Natural size = 24 bytes (8+4+4+1+1+2+pad4).
// ~2-3 per cache line in sequential scan. NO constructors, NO destructors.
struct Order {
    uint64_t id;       // monotonically increasing, starts at 1. 0 = empty sentinel in CancelMap
    uint32_t price;    // integer ticks --- NO floating point
    uint32_t quantity;
    uint8_t  side;     // 0 = buy, 1 = sell
    uint8_t  type;     // 0 = limit order, 1 = cancel
    uint16_t _pad;     // explicit pad
};

static_assert(sizeof(Order) == 24);
static_assert(std::is_trivially_copyable_v<Order>);
