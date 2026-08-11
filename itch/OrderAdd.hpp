#pragma once
#include "ITCHParser.hpp"

namespace itch {

struct OrderAdd {
    uint64_t order_ref = 0;
    uint32_t price = 0;
    uint32_t quantity = 0;
    uint8_t side = 0;
    char symbol[9] = {};

    explicit OrderAdd(const ITCHMessage& msg) {
        order_ref = msg.order_ref;
        price = msg.price;
        quantity = msg.quantity;
        side = msg.side;
        for (int i = 0; i < 9; ++i) symbol[i] = msg.symbol[i];
    }
};

}
