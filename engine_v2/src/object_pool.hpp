#pragma once
#include <vector>
#include <cstdint>
#include <stdexcept>

template<typename T>
class ObjectPool {
private:
    std::vector<T> data_;
    std::vector<uint32_t> free_list_;
    uint32_t capacity_;

public:
    ObjectPool(uint32_t capacity = 1000000) : capacity_(capacity) {
        data_.resize(capacity + 1);
        free_list_.reserve(capacity);
        for (uint32_t i = capacity; i > 0; --i) {
            free_list_.push_back(i);
        }
    }

    uint32_t allocate() {
        if (free_list_.empty()) return 0;
        uint32_t idx = free_list_.back();
        free_list_.pop_back();
        return idx;
    }

    void free(uint32_t idx) {
        if (idx == 0 || idx > capacity_) return;
        free_list_.push_back(idx);
    }

    T* get(uint32_t idx) {
        if (idx == 0 || idx > capacity_) return nullptr;
        return &data_[idx];
    }
};
