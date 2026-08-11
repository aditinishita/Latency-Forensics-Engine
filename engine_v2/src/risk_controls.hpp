#pragma once
#include "order_book.hpp"

class RiskControls {
public:
    enum class STPMode {
        CancelNewest,
        CancelOldest,
        DecrementBoth
    };

    RiskControls(OrderBook& book);



    bool evaluate_stp(FastOrder& o, const ExtendedOrderPayload& p, STPMode mode = STPMode::CancelNewest);

private:
    OrderBook& book_;
};
