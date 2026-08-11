#pragma once

#include <cstddef>
#include <cstdint>

namespace ultra {

class Arena {
public:
    Arena(void* memory, std::size_t bytes) noexcept
        : base_(static_cast<uint8_t*>(memory)), capacity_(bytes) {}

    void reset() noexcept { offset_ = 0; }

    void* allocate(std::size_t bytes, std::size_t alignment = alignof(std::max_align_t)) noexcept {
        const std::size_t aligned = (offset_ + alignment - 1) & ~(alignment - 1);
        if (aligned + bytes > capacity_) {
            return nullptr;
        }
        offset_ = aligned + bytes;
        return base_ + aligned;
    }

    std::size_t used() const noexcept { return offset_; }

private:
    uint8_t* base_ = nullptr;
    std::size_t capacity_ = 0;
    std::size_t offset_ = 0;
};

}
