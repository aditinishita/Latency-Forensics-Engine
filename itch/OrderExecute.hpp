#pragma once
#include "ITCHParser.hpp"

namespace itch {

struct OrderExecute {
    uint64_t order_ref = 0;
    uint32_t executed_quantity = 0;

    explicit OrderExecute(const ITCHMessage& msg)
        : order_ref(msg.order_ref), executed_quantity(msg.quantity) {}
};

}
