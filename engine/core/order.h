#pragma once
#include <cstdint>
#include <type_traits>



struct Order {
    uint64_t id;
    uint32_t price;
    uint32_t quantity;
    uint8_t  side;
    uint8_t  type;
    uint16_t _pad;
};

static_assert(sizeof(Order) == 24);
static_assert(std::is_trivially_copyable_v<Order>);
