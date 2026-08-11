#pragma once
#include "../engine/core/risk_layer.h"

namespace gateway {

class RiskGateway {
public:
    explicit RiskGateway(RiskLayer& risk_layer) : risk_layer_(risk_layer) {}

    RiskCheckResult check(const Order& order, const FIFOOrderBook& book) {
        return risk_layer_.check(order, book);
    }

private:
    RiskLayer& risk_layer_;
};

}
