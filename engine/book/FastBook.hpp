#pragma once

#include <algorithm>
#include <cstdint>

namespace ultra {

struct alignas(64) Level {
    int32_t price = 0;
    int32_t qty = 0;
    char pad[56]{};
};

static_assert(sizeof(Level) == 64);

template <uint32_t MinPrice = 8000, uint32_t PriceLevels = 4096>
class FastBook {
public:
    void reset() noexcept {
        best_bid_ = 0;
        best_ask_ = PriceLevels - 1;
        for (uint32_t i = 0; i < PriceLevels; ++i) {
            bids_[i].price = static_cast<int32_t>(MinPrice + i);
            bids_[i].qty = 0;
            asks_[i].price = static_cast<int32_t>(MinPrice + i);
            asks_[i].qty = 0;
        }
    }

    void seed_inside(uint32_t mid_price, int32_t qty) noexcept {
        const uint32_t bid = price_to_index(mid_price - 1);
        const uint32_t ask = price_to_index(mid_price + 1);
        bids_[bid].qty = qty;
        asks_[ask].qty = qty;
        best_bid_ = bid;
        best_ask_ = ask;
    }

    void apply(uint8_t side, uint32_t price, int32_t qty_delta) noexcept {
        const uint32_t idx = price_to_index(price);
        Level& level = side == 0 ? bids_[idx] : asks_[idx];
        level.qty = std::max(0, level.qty + qty_delta);

        if (side == 0) {
            if (level.qty > 0 && idx > best_bid_) {
                best_bid_ = idx;
            } else if (idx == best_bid_ && level.qty == 0) {
                while (best_bid_ > 0 && bids_[best_bid_].qty == 0) {
                    --best_bid_;
                }
            }
        } else {
            if (level.qty > 0 && idx < best_ask_) {
                best_ask_ = idx;
            } else if (idx == best_ask_ && level.qty == 0) {
                while (best_ask_ + 1 < PriceLevels && asks_[best_ask_].qty == 0) {
                    ++best_ask_;
                }
            }
        }
    }

    int32_t best_bid_price() const noexcept { return bids_[best_bid_].price; }
    int32_t best_ask_price() const noexcept { return asks_[best_ask_].price; }
    int32_t best_bid_qty() const noexcept { return bids_[best_bid_].qty; }
    int32_t best_ask_qty() const noexcept { return asks_[best_ask_].qty; }

private:
    static uint32_t price_to_index(uint32_t price) noexcept {
        return price - MinPrice;
    }

    alignas(64) Level bids_[PriceLevels]{};
    alignas(64) Level asks_[PriceLevels]{};
    uint32_t best_bid_ = 0;
    uint32_t best_ask_ = PriceLevels - 1;
};

}
