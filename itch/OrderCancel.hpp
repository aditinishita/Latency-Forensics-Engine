#pragma once
#include "ITCHParser.hpp"

namespace itch {

struct OrderCancel {
    uint64_t order_ref = 0;
    uint32_t canceled_quantity = 0;

    explicit OrderCancel(const ITCHMessage& msg)
        : order_ref(msg.order_ref), canceled_quantity(msg.quantity) {}
};

}
