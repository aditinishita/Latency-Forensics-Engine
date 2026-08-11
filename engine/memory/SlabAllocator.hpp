#pragma once

#include "Arena.hpp"

#include <cstddef>

namespace ultra {

template <std::size_t ObjectBytes, std::size_t Capacity>
class SlabAllocator {
public:
    void* acquire() noexcept {
        if (free_head_) {
            Node* node = free_head_;
            free_head_ = node->next;
            return node;
        }
        return arena_.allocate(ObjectBytes, 64);
    }

    void release(void* ptr) noexcept {
        Node* node = static_cast<Node*>(ptr);
        node->next = free_head_;
        free_head_ = node;
    }

private:
    struct Node {
        Node* next;
    };

    alignas(64) unsigned char memory_[ObjectBytes * Capacity]{};
    Arena arena_{memory_, sizeof(memory_)};
    Node* free_head_ = nullptr;
};

}
