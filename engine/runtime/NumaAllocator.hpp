#pragma once
#include <cstddef>
#include <cstdlib>
#include <cstring>

namespace runtime {

struct NumaAllocation {
    void* ptr = nullptr;
    size_t bytes = 0;
    int node = -1;
    bool node_local = false;
};

class NumaAwareAllocator {
public:
    static NumaAllocation allocate_on_node(size_t bytes, int node) {
        NumaAllocation out{};
        out.bytes = bytes;
        out.node = node;
#if defined(__linux__) && defined(LATENCY_FORENSICS_HAS_LIBNUMA)
        out.ptr = numa_alloc_onnode(bytes, node);
        out.node_local = out.ptr != nullptr;
#else
        out.ptr = std::aligned_alloc(64, align64(bytes));
        out.node_local = node <= 0;
#endif
        if (out.ptr) std::memset(out.ptr, 0, bytes);
        return out;
    }

    static void free_allocation(NumaAllocation& allocation) {
        if (!allocation.ptr) return;
#if defined(__linux__) && defined(LATENCY_FORENSICS_HAS_LIBNUMA)
        numa_free(allocation.ptr, allocation.bytes);
#else
        std::free(allocation.ptr);
#endif
        allocation = {};
    }

private:
    static size_t align64(size_t bytes) {
        return (bytes + 63u) & ~static_cast<size_t>(63u);
    }
};

}
