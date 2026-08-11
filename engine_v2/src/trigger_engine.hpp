#pragma once
#include "order_book.hpp"
#include <vector>

class ExecutionRouter;

class TriggerEngine {
private:
    struct TriggerNode {
        FastOrder order;
        uint32_t trigger_price;
        bool is_market;
    };

    std::vector<TriggerNode> trigger_ladder_bids_[65536];
    std::vector<TriggerNode> trigger_ladder_asks_[65536];

    ExecutionRouter* router_;

public:
    void set_router(ExecutionRouter* router);
    void add_trigger(const FastOrder& o, uint32_t trigger_price, bool is_market);
    void on_market_move(uint32_t new_price);
};
