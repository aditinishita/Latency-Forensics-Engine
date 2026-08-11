#pragma once

#include <cstdint>
#include <type_traits>

namespace ultra {

struct alignas(32) BinaryFastPacket {
    uint64_t order_id;
    uint32_t price;
    uint32_t quantity;
    uint8_t side;
    uint8_t type;
    uint16_t flags;
    uint32_t symbol_id;
    uint64_t sequence;
};

static_assert(sizeof(BinaryFastPacket) == 32);
static_assert(std::is_trivially_copyable<BinaryFastPacket>::value);

struct FastOrder {
    uint64_t order_id;
    uint32_t price;
    uint32_t quantity;
    uint8_t side;
    uint8_t type;
};

}
