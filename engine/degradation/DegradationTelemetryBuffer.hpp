#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

template <typename T, std::size_t Capacity>
class DegradationTelemetryBuffer {
private:
    std::array<T, Capacity> data_ = {};
    std::size_t size_ = 0;
    uint32_t dropped_ = 0;

public:
    bool push_back(const T& item) {
        if (size_ >= Capacity) {
            dropped_++;
            return false;
        }
        data_[size_++] = item;
        return true;
    }

    void clear() {
        size_ = 0;
        dropped_ = 0;
    }

    bool empty() const { return size_ == 0; }
    std::size_t size() const { return size_; }
    std::size_t capacity() const { return Capacity; }
    uint32_t dropped() const { return dropped_; }

    const T& back() const { return data_[size_ - 1]; }
    const T& operator[](std::size_t idx) const { return data_[idx]; }

    const T* begin() const { return data_.data(); }
    const T* end() const { return data_.data() + size_; }
};

