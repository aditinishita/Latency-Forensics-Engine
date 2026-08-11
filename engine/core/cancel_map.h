#pragma once
#include <cstdint>
#include <cstring>



struct OrderRecord {
    uint64_t order_id;
    uint32_t price;
    uint32_t qty;
    uint8_t  side;
    uint8_t  _pad[7];
};
static_assert(sizeof(OrderRecord) == 24);



class CancelMap {
public:
    OrderRecord* slots_;
    uint32_t     capacity_;
    uint32_t     size_;

    void init(uint32_t cap) {
        capacity_ = cap;
        size_     = 0;
        slots_    = new OrderRecord[cap];
        memset(slots_, 0, sizeof(OrderRecord) * cap);
    }

    void insert(const OrderRecord& rec) {
        slots_[rec.order_id] = rec;
        size_++;
    }

    OrderRecord* lookup(uint64_t id) {
        if (slots_[id].order_id == id)
            return &slots_[id];
        return nullptr;
    }

    void remove(uint64_t id) {
        slots_[id].order_id = 0;
        size_--;
    }

    float load_factor() const {
        return (float)size_ / (float)capacity_;
    }

    void destroy() {
        delete[] slots_;
        slots_ = nullptr;
    }
};
