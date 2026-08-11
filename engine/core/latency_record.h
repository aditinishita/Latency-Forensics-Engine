#pragma once
#include <cstdint>



struct PackedLatencyRecord {
    uint32_t ingress_to_queue;
    uint32_t queue_wait;
    uint32_t match_latency;
    uint32_t publish_latency;
};
static_assert(sizeof(PackedLatencyRecord) == 16);


struct alignas(64) FullLatencyRecord {
    uint64_t t0, t1, t2, t3, t4, t5, order_id, _pad;
};
static_assert(sizeof(FullLatencyRecord) == 64);


struct alignas(64) SpikeEvent {
    uint64_t order_id;
    uint64_t t0_absolute;
    uint64_t total_latency_tsc;
    uint64_t queue_wait_tsc;
    uint64_t match_latency_tsc;
    uint32_t queue_depth_at_spike;
    uint32_t best_bid_px;
    uint32_t best_ask_px;
    uint32_t batch_size;
    uint32_t node_pool_remaining;
    uint32_t cancel_map_occupancy;
};
static_assert(sizeof(SpikeEvent) == 64);





enum class PathTag : uint8_t {
    UNKNOWN            = 0,
    LIMIT_ADD          = 1,
    LIMIT_CROSS        = 2,
    CANCEL_HIT         = 3,
    CANCEL_MISS        = 4,
    MARKET_SWEEP_1     = 5,
    MARKET_SWEEP_2     = 6,
    MARKET_SWEEP_3_5   = 7,
    MARKET_SWEEP_6_10  = 8,
    MARKET_SWEEP_10_PLUS= 9,
    IOC_PARTIAL        = 10,
    FOK_FAIL           = 11,
    EMPTY_REJECT       = 12,
    ADVANCED_PATH      = 13,
    QUEUE_DELAY_SPIKE  = 14,
    MATCH_DELAY_SPIKE  = 15,
};
static constexpr int PATH_TAG_COUNT = 16;

inline const char* path_tag_name(PathTag t) {
    switch (t) {
        case PathTag::LIMIT_ADD:          return "LIMIT_ADD";
        case PathTag::LIMIT_CROSS:        return "LIMIT_CROSS";
        case PathTag::CANCEL_HIT:         return "CANCEL_HIT";
        case PathTag::CANCEL_MISS:        return "CANCEL_MISS";
        case PathTag::MARKET_SWEEP_1:     return "MARKET_SWEEP_1";
        case PathTag::MARKET_SWEEP_2:     return "MARKET_SWEEP_2";
        case PathTag::MARKET_SWEEP_3_5:   return "MARKET_SWEEP_3_5";
        case PathTag::MARKET_SWEEP_6_10:  return "MARKET_SWEEP_6_10";
        case PathTag::MARKET_SWEEP_10_PLUS:return "MARKET_SWEEP_10_PLUS";
        case PathTag::IOC_PARTIAL:        return "IOC_PARTIAL";
        case PathTag::FOK_FAIL:           return "FOK_FAIL";
        case PathTag::EMPTY_REJECT:       return "EMPTY_REJECT";
        case PathTag::ADVANCED_PATH:      return "ADVANCED_PATH";
        case PathTag::QUEUE_DELAY_SPIKE:  return "QUEUE_DELAY_SPIKE";
        case PathTag::MATCH_DELAY_SPIKE:  return "MATCH_DELAY_SPIKE";
        default:                          return "UNKNOWN";
    }
}





struct ForensicRecord {
    uint64_t seq;
    uint32_t latency_ns;
    uint32_t book_depth;
    uint32_t best_bid;
    uint32_t best_ask;
    uint8_t  path_tag;
    uint8_t  levels;
    uint16_t _pad;
};
static_assert(sizeof(ForensicRecord) == 32);






template<uint32_t SIZE>
struct SpikeCaptureRing {
    static_assert((SIZE & (SIZE - 1)) == 0, "SIZE must be power of 2");
    ForensicRecord slots[SIZE];
    uint32_t write_idx = 0;
    uint32_t count     = 0;

    void push(const ForensicRecord& r) noexcept {
        slots[write_idx & (SIZE - 1)] = r;
        write_idx++;
        if (count < SIZE) count++;
    }

    uint32_t size() const noexcept { return count; }

    const ForensicRecord& at(uint32_t i) const noexcept {
        uint32_t start = (count < SIZE) ? 0 : write_idx;
        return slots[(start + i) & (SIZE - 1)];
    }
};
