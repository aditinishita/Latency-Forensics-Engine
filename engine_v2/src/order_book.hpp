#pragma once
#include "object_pool.hpp"
#include <cstdint>
#include <type_traits>
#include <unordered_map>

enum class OrderType : uint8_t {
    Limit = 0,
    Market = 1,
    Cancel = 2,
    Modify = 3,
    IOC = 4,
    FOK = 5,
    PostOnly = 6,
    StopMarket = 7,
    StopLimit = 8,
    Iceberg = 9,
    Hidden = 10,
    OCO = 11,
    Bracket = 12
};


struct FastOrder {
    uint64_t id;
    uint32_t price;
    uint32_t qty;
    uint32_t payload_id;
    OrderType type;
    uint8_t side;
    uint16_t _pad;
};
static_assert(sizeof(FastOrder) == 24);
static_assert(std::is_trivially_copyable_v<FastOrder>);

struct ExtendedOrderPayload {
    uint32_t stop_price;
    uint32_t reserve_qty;
    uint32_t disclosed_qty;
    uint32_t stp_group;
    uint64_t linked_order_id;
    uint8_t trigger_flags;

};

struct OrderNode {
    FastOrder order;
    uint32_t next_idx;
};

struct PriceLevel {
    uint32_t head_idx;
    uint32_t tail_idx;
    uint64_t volume;
    uint32_t order_count;
};

struct Fill {
    uint64_t maker_id;
    uint64_t taker_id;
    uint32_t price;
    uint32_t qty;
};

class OrderBook {
private:
    static constexpr uint32_t MAX_LEVELS = 65536;
    PriceLevel bids_[MAX_LEVELS];
    PriceLevel asks_[MAX_LEVELS];
    uint32_t best_bid_idx_;
    uint32_t best_ask_idx_;

    ObjectPool<OrderNode>& node_pool_;
    std::unordered_map<uint64_t, uint32_t> map_id_to_node_;

public:
    OrderBook(ObjectPool<OrderNode>& pool);

    uint32_t get_best_bid() const;
    uint32_t get_best_ask() const;


    void add_limit(const FastOrder& o);
    void cancel(uint64_t order_id);
    void modify(uint64_t order_id, uint32_t new_qty);


    uint32_t match(const FastOrder& o, Fill* out_fills);

    bool check_fok(const FastOrder& o);

    PriceLevel& get_level(uint8_t side, uint32_t price);
};
