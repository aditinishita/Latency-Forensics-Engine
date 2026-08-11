#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace ultra {

template <typename T, std::size_t Capacity>
class SpscRing {
    static_assert(Capacity >= 2, "SpscRing capacity must be at least 2");
    static_assert((Capacity & (Capacity - 1)) == 0,
                  "SpscRing capacity must be a power of two");

public:
    bool push(const T& item) noexcept {
        const uint64_t write = producer_.sequence.load(std::memory_order_relaxed);
        const uint64_t read = consumer_.sequence.load(std::memory_order_acquire);
        if (write - read == Capacity) {
            return false;
        }

        buffer_[write & (Capacity - 1)] = item;
        producer_.sequence.store(write + 1, std::memory_order_release);
        return true;
    }

    bool pop(T& item) noexcept {
        const uint64_t read = consumer_.sequence.load(std::memory_order_relaxed);
        const uint64_t write = producer_.sequence.load(std::memory_order_acquire);
        if (read == write) {
            return false;
        }

        item = buffer_[read & (Capacity - 1)];
        consumer_.sequence.store(read + 1, std::memory_order_release);
        return true;
    }

    uint64_t producer_sequence() const noexcept {
        return producer_.sequence.load(std::memory_order_relaxed);
    }

    uint64_t consumer_sequence() const noexcept {
        return consumer_.sequence.load(std::memory_order_relaxed);
    }

private:
    struct alignas(64) PaddedIndex {
        std::atomic<uint64_t> sequence{0};
        char pad[64 - sizeof(std::atomic<uint64_t>)]{};
    };

    alignas(64) std::array<T, Capacity> buffer_{};
    PaddedIndex producer_{};
    PaddedIndex consumer_{};
};

}
