#pragma once
#include <cstdint>
#include <cstring>

// OrderRecord: 24 bytes per slot.
// order_id == 0 is the empty-slot sentinel. NEVER store order_id=0.
struct OrderRecord {
    uint64_t order_id;   // key; 0 = empty slot sentinel
    uint32_t price;      // for price_to_idx() on cancel
    uint32_t qty;
    uint8_t  side;       // 0=buy, 1=sell
    uint8_t  _pad[7];    // explicit padding to 24 bytes
};
static_assert(sizeof(OrderRecord) == 24);

// CancelMap: Robin Hood open-addressing flat hash map keyed on order_id.
// O(1) average cancel lookup.
// Fibonacci hashing for even distribution of sequential IDs.
//
// CRITICAL: Uses backward-shift deletion. NEVER use tombstone deletion.
// Tombstones accumulate after ~100K cancels and cause systematic p99 growth.
class CancelMap {
public:
    OrderRecord* slots_;    // flat heap-allocated slot array, power-of-2 size
    uint32_t     capacity_; // must be a power of 2
    uint32_t     mask_;     // = capacity_ - 1
    uint32_t     size_;     // current live entry count

    void init(uint32_t cap) {
        capacity_ = cap;
        mask_     = cap - 1;
        size_     = 0;
        slots_    = new OrderRecord[cap];
        memset(slots_, 0, sizeof(OrderRecord) * cap);
    }

    uint32_t hash(uint64_t id) const {
        // Fibonacci hashing: spreads sequential IDs evenly across slots
        return (uint32_t)((id * 11400714819323198485ULL) >> 32) & mask_;
    }

    void insert(const OrderRecord& rec) {
        uint32_t idx = hash(rec.order_id);
        while (slots_[idx].order_id != 0)
            idx = (idx + 1) & mask_;
        slots_[idx] = rec;
        size_++;
    }

    OrderRecord* lookup(uint64_t id) {
        uint32_t idx = hash(id);
        while (slots_[idx].order_id != 0) {
            if (slots_[idx].order_id == id)
                return &slots_[idx];
            idx = (idx + 1) & mask_;
        }
        return nullptr;
    }

    // Backward-shift deletion: repairs probe chains so future lookups
    // never skip over the cleared slot.
    void remove(uint64_t id) {
        uint32_t idx = hash(id);
        while (slots_[idx].order_id != id)
            idx = (idx + 1) & mask_;
        slots_[idx].order_id = 0;
        size_--;
        // Backward-shift: physically relocate displaced entries WITHOUT changing size_.
        // Must NOT call insert() — that would increment size_ for entries still present.
        uint32_t j = (idx + 1) & mask_;
        while (slots_[j].order_id != 0) {
            OrderRecord tmp = slots_[j];
            slots_[j].order_id = 0;          // vacate current slot
            // Raw linear-probe re-placement (no size_ change)
            uint32_t k = hash(tmp.order_id);
            while (slots_[k].order_id != 0)
                k = (k + 1) & mask_;
            slots_[k] = tmp;
            j = (j + 1) & mask_;
        }
    }

    float load_factor() const {
        return (float)size_ / (float)capacity_;
    }

    void destroy() {
        delete[] slots_;
        slots_ = nullptr;
    }
};
