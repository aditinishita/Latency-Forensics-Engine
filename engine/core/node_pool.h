#pragma once
#include <cstdint>
#include <cassert>

// OrderNode: 24 bytes (8+4+4+8).
// One resting order in the book's FIFO queue.
// Pool-allocated nodes form an intrusive linked list at each price level.
struct OrderNode {
    uint64_t   order_id;  // ID of the order resting at this slot
    uint32_t   qty;       // remaining quantity (decremented on partial fills)
    uint32_t   _pad;      // explicit padding
    OrderNode* next;      // next order at same price level (FIFO chain); nullptr = end
};
static_assert(sizeof(OrderNode) == 24);

// NodePool: fixed-size slab allocator.
// alloc() and free() are O(1) stack operations.
// Zero heap allocation in hot path after init().
class NodePool {
public:
    OrderNode*  nodes_;      // pre-allocated slab: new OrderNode[cap]
    OrderNode** free_list_;  // stack of pointers to free nodes
    uint32_t    top_;        // stack top index; alloc() decrements, free() increments
    uint32_t    capacity_;   // total node count; never changes after init()

    void init(uint32_t cap) {
        capacity_ = cap;
        nodes_     = new OrderNode[cap];
        free_list_ = new OrderNode*[cap];
        for (uint32_t i = 0; i < cap; i++)
            free_list_[i] = &nodes_[i];
        top_ = cap;
    }

    OrderNode* alloc() {
        if (top_ == 0) return nullptr;  // pool exhausted
        return free_list_[--top_];      // O(1)
    }

    void free(OrderNode* n) {
        free_list_[top_++] = n;  // O(1). No bounds check needed.
    }

    uint32_t remaining() const { return top_; }

    void destroy() {
        delete[] nodes_;
        delete[] free_list_;
        nodes_     = nullptr;
        free_list_ = nullptr;
    }
};
