#pragma once
#include "../engine/core/order.h"
#include <cstdint>
#include <string>

struct ItchReplayStats {
    uint32_t orders_written = 0;
    uint64_t messages_read = 0;
    uint64_t add_messages = 0;
    uint64_t cancel_messages = 0;
    uint64_t execution_messages = 0;
    uint64_t replace_messages = 0;
    uint64_t skipped_messages = 0;
    char selected_symbol[9] = {};
};

bool load_itch_orders(const std::string& path,
                      const std::string& symbol,
                      Order* out,
                      uint32_t max_orders,
                      uint32_t min_price,
                      ItchReplayStats* stats);
