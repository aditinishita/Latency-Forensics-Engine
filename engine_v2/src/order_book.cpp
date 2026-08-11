#include "order_book.hpp"
#include <algorithm>

OrderBook::OrderBook(ObjectPool<OrderNode>& pool) : node_pool_(pool) {
    best_bid_idx_ = 0;
    best_ask_idx_ = MAX_LEVELS - 1;
    for (uint32_t i = 0; i < MAX_LEVELS; ++i) {
        bids_[i] = {0, 0, 0, 0};
        asks_[i] = {0, 0, 0, 0};
    }
}

uint32_t OrderBook::get_best_bid() const { return best_bid_idx_; }
uint32_t OrderBook::get_best_ask() const { return best_ask_idx_; }

PriceLevel& OrderBook::get_level(uint8_t side, uint32_t price) {
    if (price >= MAX_LEVELS) price = MAX_LEVELS - 1;
    return (side == 0) ? bids_[price] : asks_[price];
}

void OrderBook::add_limit(const FastOrder& o) {
    uint32_t node_idx = node_pool_.allocate();
    if (!node_idx) return;

    OrderNode* n = node_pool_.get(node_idx);
    n->order = o;
    n->next_idx = 0;

    PriceLevel& lv = get_level(o.side, o.price);
    if (lv.head_idx == 0) {
        lv.head_idx = lv.tail_idx = node_idx;
    } else {
        node_pool_.get(lv.tail_idx)->next_idx = node_idx;
        lv.tail_idx = node_idx;
    }
    lv.volume += o.qty;
    lv.order_count++;
    map_id_to_node_[o.id] = node_idx;

    if (o.side == 0 && o.price > best_bid_idx_) best_bid_idx_ = o.price;
    if (o.side == 1 && o.price < best_ask_idx_) best_ask_idx_ = o.price;
}

void OrderBook::cancel(uint64_t order_id) {
    auto it = map_id_to_node_.find(order_id);
    if (it == map_id_to_node_.end()) return;

    uint32_t target_idx = it->second;
    OrderNode* target = node_pool_.get(target_idx);
    PriceLevel& lv = get_level(target->order.side, target->order.price);

    uint32_t prev_idx = 0;
    uint32_t curr_idx = lv.head_idx;
    while (curr_idx != 0 && curr_idx != target_idx) {
        prev_idx = curr_idx;
        curr_idx = node_pool_.get(curr_idx)->next_idx;
    }
    if (curr_idx == 0) return;

    if (prev_idx != 0) {
        node_pool_.get(prev_idx)->next_idx = target->next_idx;
    } else {
        lv.head_idx = target->next_idx;
    }
    if (lv.tail_idx == target_idx) {
        lv.tail_idx = prev_idx;
    }

    lv.volume -= target->order.qty;
    lv.order_count--;
    map_id_to_node_.erase(it);
    node_pool_.free(target_idx);

    if (lv.order_count == 0) {
        if (target->order.side == 0 && target->order.price == best_bid_idx_) {
            while (best_bid_idx_ > 0 && bids_[best_bid_idx_].order_count == 0) best_bid_idx_--;
        } else if (target->order.side == 1 && target->order.price == best_ask_idx_) {
            while (best_ask_idx_ < MAX_LEVELS && asks_[best_ask_idx_].order_count == 0) best_ask_idx_++;
        }
    }
}

void OrderBook::modify(uint64_t order_id, uint32_t new_qty) {
    auto it = map_id_to_node_.find(order_id);
    if (it != map_id_to_node_.end()) {
        OrderNode* target = node_pool_.get(it->second);
        PriceLevel& lv = get_level(target->order.side, target->order.price);

        if (new_qty < target->order.qty) {
            lv.volume -= (target->order.qty - new_qty);
            target->order.qty = new_qty;
        } else {


            FastOrder new_o = target->order;
            new_o.qty = new_qty;
            cancel(order_id);
            add_limit(new_o);
        }
    }
}

bool OrderBook::check_fok(const FastOrder& o) {
    uint32_t remaining = o.qty;
    if (o.side == 0) {
        uint32_t price = best_ask_idx_;
        while (price <= o.price && remaining > 0 && price < MAX_LEVELS) {
            if (asks_[price].volume >= remaining) return true;
            remaining -= asks_[price].volume;
            price++;
        }
    } else {
        uint32_t price = best_bid_idx_;
        while (price >= o.price && remaining > 0 && price > 0) {
            if (bids_[price].volume >= remaining) return true;
            remaining -= bids_[price].volume;
            price--;
        }
    }
    return remaining == 0;
}

uint32_t OrderBook::match(const FastOrder& o, Fill* out_fills) {
    uint32_t fill_count = 0;
    uint32_t remaining = o.qty;

    if (o.side == 0) {
        while (remaining > 0 && best_ask_idx_ <= o.price && best_ask_idx_ < MAX_LEVELS) {
            PriceLevel& lv = asks_[best_ask_idx_];
            while (lv.head_idx != 0 && remaining > 0) {
                OrderNode* maker = node_pool_.get(lv.head_idx);
                uint32_t exec_qty = std::min(maker->order.qty, remaining);

                out_fills[fill_count++] = {maker->order.id, o.id, best_ask_idx_, exec_qty};

                maker->order.qty -= exec_qty;
                lv.volume -= exec_qty;
                remaining -= exec_qty;

                if (maker->order.qty == 0) {
                    uint32_t next = maker->next_idx;
                    map_id_to_node_.erase(maker->order.id);
                    node_pool_.free(lv.head_idx);
                    lv.head_idx = next;
                    lv.order_count--;
                    if (lv.head_idx == 0) lv.tail_idx = 0;
                }
            }
            if (lv.order_count == 0) {
                while (best_ask_idx_ < MAX_LEVELS && asks_[best_ask_idx_].order_count == 0) best_ask_idx_++;
            }
        }
    } else {
        while (remaining > 0 && best_bid_idx_ >= o.price) {
            if (bids_[best_bid_idx_].order_count == 0) break;

            PriceLevel& lv = bids_[best_bid_idx_];
            while (lv.head_idx != 0 && remaining > 0) {
                OrderNode* maker = node_pool_.get(lv.head_idx);
                uint32_t exec_qty = std::min(maker->order.qty, remaining);

                out_fills[fill_count++] = {maker->order.id, o.id, best_bid_idx_, exec_qty};

                maker->order.qty -= exec_qty;
                lv.volume -= exec_qty;
                remaining -= exec_qty;

                if (maker->order.qty == 0) {
                    uint32_t next = maker->next_idx;
                    map_id_to_node_.erase(maker->order.id);
                    node_pool_.free(lv.head_idx);
                    lv.head_idx = next;
                    lv.order_count--;
                    if (lv.head_idx == 0) lv.tail_idx = 0;
                }
            }
            if (lv.order_count == 0) {
                while (best_bid_idx_ > 0 && bids_[best_bid_idx_].order_count == 0) best_bid_idx_--;
            }
        }
    }
    return fill_count;
}
