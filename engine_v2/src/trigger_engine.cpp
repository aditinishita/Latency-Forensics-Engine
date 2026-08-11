#include "trigger_engine.hpp"
#include "execution_router.hpp"

void TriggerEngine::set_router(ExecutionRouter* router) {
    router_ = router;
}

void TriggerEngine::add_trigger(const FastOrder& o, uint32_t trigger_price, bool is_market) {
    if (trigger_price >= 65536) return;
    if (o.side == 0) {
        trigger_ladder_bids_[trigger_price].push_back({o, trigger_price, is_market});
    } else {
        trigger_ladder_asks_[trigger_price].push_back({o, trigger_price, is_market});
    }
}

void TriggerEngine::on_market_move(uint32_t new_price) {
    if (new_price >= 65536) return;




    if (!trigger_ladder_bids_[new_price].empty()) {
        for (auto& t : trigger_ladder_bids_[new_price]) {
            FastOrder active = t.order;
            active.type = t.is_market ? OrderType::Market : OrderType::Limit;
            router_->inject_triggered(active);
        }
        trigger_ladder_bids_[new_price].clear();
    }

    if (!trigger_ladder_asks_[new_price].empty()) {
        for (auto& t : trigger_ladder_asks_[new_price]) {
            FastOrder active = t.order;
            active.type = t.is_market ? OrderType::Market : OrderType::Limit;
            router_->inject_triggered(active);
        }
        trigger_ladder_asks_[new_price].clear();
    }
}
