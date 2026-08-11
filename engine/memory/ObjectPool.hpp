#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <new>

namespace ultra {

template <typename T, std::size_t Capacity>
class ObjectPool {
public:
    ObjectPool() noexcept {
        for (std::size_t i = 0; i < Capacity; ++i) {
            free_list_[i] = static_cast<uint32_t>(Capacity - 1 - i);
        }
        free_count_ = Capacity;
    }

    template <typename... Args>
    T* acquire(Args&&... args) noexcept {
        if (free_count_ == 0) {
            return nullptr;
        }
        const uint32_t idx = free_list_[--free_count_];
        return new (&storage_[idx]) T(static_cast<Args&&>(args)...);
    }

    void release(T* object) noexcept {
        if (!object) {
            return;
        }
        object->~T();
        const auto* first = reinterpret_cast<const uint8_t*>(&storage_[0]);
        const auto* ptr = reinterpret_cast<const uint8_t*>(object);
        const uint32_t idx = static_cast<uint32_t>((ptr - first) / sizeof(Slot));
        free_list_[free_count_++] = idx;
    }

private:
    using Slot = typename std::aligned_storage<sizeof(T), alignof(T)>::type;

    alignas(64) Slot storage_[Capacity]{};
    std::array<uint32_t, Capacity> free_list_{};
    std::size_t free_count_ = 0;
};

}
