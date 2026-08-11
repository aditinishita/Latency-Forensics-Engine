#pragma once
#include "order_book.hpp"
#include <unordered_map>

class ExecutionRouter;

class IcebergManager {
private:
    struct IcebergState {
        FastOrder o;
        uint32_t total_qty;
        uint32_t disclosed_qty;
        uint32_t current_slice;
    };
    std::unordered_map<uint64_t, IcebergState> active_icebergs_;
    ExecutionRouter* router_;

public:
    void set_router(ExecutionRouter* router);
    void add_iceberg(FastOrder o, uint32_t disclosed_qty);
    void on_fill(uint64_t order_id, uint32_t filled_qty);
};
