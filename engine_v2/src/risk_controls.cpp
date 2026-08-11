#include "risk_controls.hpp"
#include <algorithm>

RiskControls::RiskControls(OrderBook& book) : book_(book) {}

bool RiskControls::evaluate_stp(FastOrder& o, const ExtendedOrderPayload& p, STPMode ) {
    if (p.stp_group == 0) return false;





    return false;
}
