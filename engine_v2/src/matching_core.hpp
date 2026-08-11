#pragma once
#include "order_book.hpp"

class MatchingCore {
private:
    OrderBook& book_;

public:
    MatchingCore(OrderBook& book);


    uint32_t process_fast_order(FastOrder& o, Fill* out_fills);


    uint32_t execute_ioc(FastOrder& o, Fill* out_fills);
    uint32_t execute_fok(FastOrder& o, Fill* out_fills);
    uint32_t execute_market(FastOrder& o, Fill* out_fills);
    uint32_t execute_limit(FastOrder& o, Fill* out_fills);
};
