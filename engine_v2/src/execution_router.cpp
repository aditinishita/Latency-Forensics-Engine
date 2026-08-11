#include "execution_router.hpp"
#include <iostream>

ExecutionRouter::ExecutionRouter(OrderBook& book)
    : core_(book), risk_(book)
{
    triggers_.set_router(this);
    icebergs_.set_router(this);
}

void ExecutionRouter::set_payload(uint32_t id, const ExtendedOrderPayload& p) {
    payloads_[id] = p;
}

void ExecutionRouter::on_order(FastOrder& o) {

    if (o.type == OrderType::StopMarket || o.type == OrderType::StopLimit) {
        if (o.payload_id > 0) {
            auto it = payloads_.find(o.payload_id);
            if (it != payloads_.end()) {
                triggers_.add_trigger(o, it->second.stop_price, o.type == OrderType::StopMarket);
            }
        }
        return;
    }

    if (o.type == OrderType::Iceberg) {
        if (o.payload_id > 0) {
            auto it = payloads_.find(o.payload_id);
            if (it != payloads_.end()) {
                icebergs_.add_iceberg(o, it->second.disclosed_qty);
            }
        }
        return;
    }


    if (o.payload_id > 0) {
        auto it = payloads_.find(o.payload_id);
        if (it != payloads_.end() && it->second.stp_group > 0) {
            if (risk_.evaluate_stp(o, it->second, RiskControls::STPMode::CancelNewest)) {
                return;
            }
        }
    }


    handle_execution(o);
}

void ExecutionRouter::inject_triggered(FastOrder& o) {
    handle_execution(o);
}

void ExecutionRouter::handle_execution(FastOrder& o) {
    uint32_t fill_count = core_.process_fast_order(o, fills_buffer_);


    for (uint32_t i = 0; i < fill_count; ++i) {
        icebergs_.on_fill(fills_buffer_[i].maker_id, fills_buffer_[i].qty);
        icebergs_.on_fill(fills_buffer_[i].taker_id, fills_buffer_[i].qty);


        triggers_.on_market_move(fills_buffer_[i].price);
    }
}
