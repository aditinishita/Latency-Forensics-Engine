#pragma once
#include <cstdint>
#include <cassert>
#include <cstring>




struct OrderNode {
    uint64_t   order_id;
    uint32_t   qty;
    uint32_t   _pad;
    OrderNode* next;
};
static_assert(sizeof(OrderNode) == 24);




class NodePool {
public:
    OrderNode*  nodes_;
    OrderNode** free_list_;
    uint32_t    top_;
    uint32_t    capacity_;

    void init(uint32_t cap) {
        capacity_ = cap;
        nodes_     = new OrderNode[cap];
        free_list_ = new OrderNode*[cap];


        memset(nodes_, 0, sizeof(OrderNode) * cap);
        memset(free_list_, 0, sizeof(OrderNode*) * cap);

        for (uint32_t i = 0; i < cap; i++)
            free_list_[i] = &nodes_[i];
        top_ = cap;
    }

    OrderNode* alloc() {
        if (top_ == 0) return nullptr;
        return free_list_[--top_];
    }

    void free(OrderNode* n) {
        free_list_[top_++] = n;
    }

    uint32_t remaining() const { return top_; }

    void destroy() {
        delete[] nodes_;
        delete[] free_list_;
        nodes_     = nullptr;
        free_list_ = nullptr;
    }
};
