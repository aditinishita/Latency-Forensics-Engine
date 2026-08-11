#pragma once
#include "../core/risk_layer.h"
#include "../../itch/BookRebuilder.hpp"
#include "DpdkFeedHandler.hpp"
#include <cstdint>

namespace network {

struct GatewayResult {
    FillResult fill{};
    RiskCheckResult risk{};
    PacketTimestamp timestamps{};
    bool accepted = false;
};

class MarketDataGateway {
public:
    MarketDataGateway(itch::BookRebuilder& rebuilder, RiskLayer* risk_layer = nullptr)
        : rebuilder_(rebuilder), risk_layer_(risk_layer) {}

    GatewayResult process(rte_mbuf* mbuf) {
        FeedEvent event = feed_.on_rx(mbuf);
        GatewayResult result{};
        result.timestamps = event.timestamps;

        result.fill = rebuilder_.apply(event.message);
        result.timestamps.book_tsc = tsc_now();

        if (risk_layer_) {
            Order synthetic = parser_.to_order(event.message);
            result.risk = risk_layer_->check(synthetic, rebuilder_.book());
        } else {
            result.risk = {RiskAction::PASS, nullptr};
        }
        result.timestamps.risk_tsc = tsc_now();
        result.accepted = result.risk.action == RiskAction::PASS;
        result.timestamps.response_tsc = tsc_now();
        return result;
    }

private:
    DpdkFeedHandler feed_;
    itch::BookRebuilder& rebuilder_;
    RiskLayer* risk_layer_;
    itch::ITCHParser parser_;
};

}
