#pragma once
#include "order_book.hpp"
#include "matching_core.hpp"
#include "risk_controls.hpp"
#include "trigger_engine.hpp"
#include "iceberg_manager.hpp"

class ExecutionRouter {
private:
    MatchingCore core_;
    RiskControls risk_;
    TriggerEngine triggers_;
    IcebergManager icebergs_;


    std::unordered_map<uint32_t, ExtendedOrderPayload> payloads_;

    Fill fills_buffer_[65536];

public:
    ExecutionRouter(OrderBook& book);

    void set_payload(uint32_t id, const ExtendedOrderPayload& p);


    void on_order(FastOrder& o);


    void inject_triggered(FastOrder& o);

private:
    void handle_execution(FastOrder& o);
};
