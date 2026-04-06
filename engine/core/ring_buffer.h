#pragma once
#include <atomic>
#include <cstdint>

// FillRecord: 32 bytes per fill event.
// Written to ring from engine thread. Drained to BinaryLog by drain thread.
struct FillRecord {
    uint64_t aggressor_id;   // order ID that caused the match (crossed the spread)
    uint64_t resting_id;     // order ID that was resting in the book
    uint32_t price;          // fill price in ticks
    uint32_t qty;            // quantity filled
    uint64_t timestamp_tsc;  // absolute TSC at fill time
};
static_assert(sizeof(FillRecord) == 32);

// RingBuffer<T, N>: SPSC lock-free power-of-2 ring buffer.
// Producer: engine thread (push). Consumer: drain thread (pop).
// Never blocks the engine for disk I/O.
template<typename T, uint32_t N>
class RingBuffer {
    static_assert((N & (N - 1)) == 0, "N must be power of 2");
public:
    T buffer_[N];
    alignas(64) std::atomic<uint32_t> head_{0};  // producer write pos - own cache line
    alignas(64) std::atomic<uint32_t> tail_{0};  // consumer read pos - own cache line

    // Called from engine thread only.
    bool push(const T& item) {
        uint32_t h      = head_.load(std::memory_order_relaxed);
        uint32_t next_h = (h + 1) & (N - 1);
        if (next_h == tail_.load(std::memory_order_acquire))
            return false;  // full
        buffer_[h] = item;
        head_.store(next_h, std::memory_order_release);
        return true;
    }

    // Called from drain thread only.
    bool pop(T& out) {
        uint32_t t = tail_.load(std::memory_order_relaxed);
        if (t == head_.load(std::memory_order_acquire))
            return false;  // empty
        out = buffer_[t];
        tail_.store((t + 1) & (N - 1), std::memory_order_release);
        return true;
    }
};
