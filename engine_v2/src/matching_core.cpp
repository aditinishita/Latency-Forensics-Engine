#include "matching_core.hpp"

MatchingCore::MatchingCore(OrderBook& book) : book_(book) {}

uint32_t MatchingCore::process_fast_order(FastOrder& o, Fill* out_fills) {
    if (o.type == OrderType::Cancel) {
        book_.cancel(o.id);
        return 0;
    } else if (o.type == OrderType::Modify) {
        book_.modify(o.id, o.qty);
        return 0;
    } else if (o.type == OrderType::PostOnly) {

        if (o.side == 0 && o.price >= book_.get_best_ask()) return 0;
        if (o.side == 1 && o.price <= book_.get_best_bid()) return 0;
        book_.add_limit(o);
        return 0;
    } else if (o.type == OrderType::IOC) {
        return execute_ioc(o, out_fills);
    } else if (o.type == OrderType::FOK) {
        return execute_fok(o, out_fills);
    } else if (o.type == OrderType::Market) {
        return execute_market(o, out_fills);
    } else {

        return execute_limit(o, out_fills);
    }
}

uint32_t MatchingCore::execute_limit(FastOrder& o, Fill* out_fills) {
    uint32_t count = book_.match(o, out_fills);
    uint32_t filled_qty = 0;
    for(uint32_t i = 0; i < count; ++i) filled_qty += out_fills[i].qty;
    o.qty -= filled_qty;
    if (o.qty > 0) {
        book_.add_limit(o);
    }
    return count;
}

uint32_t MatchingCore::execute_ioc(FastOrder& o, Fill* out_fills) {

    uint32_t count = book_.match(o, out_fills);
    return count;
}

uint32_t MatchingCore::execute_market(FastOrder& o, Fill* out_fills) {

    uint32_t old_price = o.price;
    o.price = (o.side == 0) ? 65535 : 0;
    uint32_t count = execute_ioc(o, out_fills);
    o.price = old_price;
    return count;
}

uint32_t MatchingCore::execute_fok(FastOrder& o, Fill* out_fills) {
    if (!book_.check_fok(o)) {
        return 0;
    }
    return execute_ioc(o, out_fills);
}
