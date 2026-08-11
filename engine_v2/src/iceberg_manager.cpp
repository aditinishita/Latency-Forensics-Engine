#include "iceberg_manager.hpp"
#include "execution_router.hpp"
#include <algorithm>

void IcebergManager::set_router(ExecutionRouter* router) {
    router_ = router;
}

void IcebergManager::add_iceberg(FastOrder o, uint32_t disclosed_qty) {
    uint32_t slice = std::min(o.qty, disclosed_qty);
    IcebergState s{o, o.qty, disclosed_qty, slice};
    active_icebergs_[o.id] = s;

    FastOrder child = s.o;
    child.qty = slice;
    child.type = OrderType::Limit;
    router_->inject_triggered(child);
}

void IcebergManager::on_fill(uint64_t order_id, uint32_t filled_qty) {
    auto it = active_icebergs_.find(order_id);
    if (it != active_icebergs_.end()) {
        IcebergState& s = it->second;
        if (s.current_slice <= filled_qty) {
            s.total_qty -= s.current_slice;
            if (s.total_qty > 0) {

                s.current_slice = std::min(s.total_qty, s.disclosed_qty);
                FastOrder child = s.o;
                child.qty = s.current_slice;
                child.type = OrderType::Limit;
                router_->inject_triggered(child);
            } else {
                active_icebergs_.erase(it);
            }
        } else {
             s.current_slice -= filled_qty;
        }
    }
}
