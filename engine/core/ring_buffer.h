#pragma once
#include <atomic>
#include <cstdint>



struct FillRecord {
    uint64_t aggressor_id;
    uint64_t resting_id;
    uint32_t price;
    uint32_t qty;
    uint64_t timestamp_tsc;
};
static_assert(sizeof(FillRecord) == 32);




template<typename T, uint32_t N>
class RingBuffer {
    static_assert((N & (N - 1)) == 0, "N must be power of 2");
public:
    T buffer_[N];
    alignas(64) std::atomic<uint32_t> head_{0};
    alignas(64) std::atomic<uint32_t> tail_{0};


    bool push(const T& item) {
        uint32_t h      = head_.load(std::memory_order_relaxed);
        uint32_t next_h = (h + 1) & (N - 1);
        if (next_h == tail_.load(std::memory_order_acquire))
            return false;
        buffer_[h] = item;
        head_.store(next_h, std::memory_order_release);
        return true;
    }


    bool pop(T& out) {
        uint32_t t = tail_.load(std::memory_order_relaxed);
        if (t == head_.load(std::memory_order_acquire))
            return false;
        out = buffer_[t];
        tail_.store((t + 1) & (N - 1), std::memory_order_release);
        return true;
    }
};
