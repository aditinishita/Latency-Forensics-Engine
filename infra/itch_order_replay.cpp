#include "itch_order_replay.h"
#include <cstdio>
#include <cstring>
#include <unordered_map>

namespace {

struct RestingOrder {
    uint32_t price;
    uint32_t qty;
    uint8_t side;
    uint16_t locate;
};

struct SymbolEntry {
    char symbol[9] = {};
};

static uint16_t be16(const unsigned char* p) {
    return (uint16_t)((uint16_t)p[0] << 8 | (uint16_t)p[1]);
}

static uint32_t be32(const unsigned char* p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint64_t be64(const unsigned char* p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v = (v << 8) | p[i];
    return v;
}

static void trim_symbol(char* s) {
    s[8] = '\0';
    for (int i = 7; i >= 0; --i) {
        if (s[i] == ' ') s[i] = '\0';
        else break;
    }
}

class PriceNormalizer {
public:
    explicit PriceNormalizer(uint32_t min_price) : min_price_(min_price) {}

    uint32_t normalize(uint32_t raw_price) {
        uint32_t coarse = raw_price / 100;
        if (!initialized_) {
            center_ = coarse;
            initialized_ = true;
        }

        int64_t offset = (int64_t)coarse - (int64_t)center_;
        int64_t idx = 2048 + offset;
        if (idx < 0) idx = 0;
        if (idx > 4095) idx = 4095;
        return min_price_ + (uint32_t)idx;
    }

private:
    uint32_t min_price_;
    uint32_t center_ = 0;
    bool initialized_ = false;
};

static bool symbol_matches(uint16_t locate,
                           const std::string& requested,
                           const std::unordered_map<uint16_t, SymbolEntry>& symbols,
                           uint16_t* selected_locate,
                           char* selected_symbol)
{
    if (locate == 0) return false;

    auto it = symbols.find(locate);
    const char* sym = (it == symbols.end()) ? "" : it->second.symbol;

    if (!requested.empty()) {
        return std::strcmp(sym, requested.c_str()) == 0;
    }

    if (*selected_locate == 0) {
        *selected_locate = locate;
        std::snprintf(selected_symbol, 9, "%s", sym[0] ? sym : "UNKNOWN");
    }
    return locate == *selected_locate;
}

static bool write_order(Order* out, uint32_t max_orders, uint32_t* count, const Order& o) {
    if (*count >= max_orders) return false;
    out[*count] = o;
    ++(*count);
    return true;
}

}

bool load_itch_orders(const std::string& path,
                      const std::string& symbol,
                      Order* out,
                      uint32_t max_orders,
                      uint32_t min_price,
                      ItchReplayStats* stats)
{
    if (!out || max_orders == 0) return false;

    ItchReplayStats local_stats{};
    ItchReplayStats& st = stats ? *stats : local_stats;
    st = {};

    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;

    std::unordered_map<uint16_t, SymbolEntry> symbols;
    std::unordered_map<uint64_t, RestingOrder> resting;
    PriceNormalizer prices(min_price);
    uint16_t selected_locate = 0;
    uint64_t synthetic_id = 9000000000000000000ULL;

    unsigned char lenbuf[2];
    unsigned char msg[64];
    uint32_t written = 0;

    while (written < max_orders && std::fread(lenbuf, 1, 2, f) == 2) {
        uint16_t len = be16(lenbuf);
        if (len == 0 || len > sizeof(msg)) {
            st.skipped_messages++;
            if (std::fseek(f, len, SEEK_CUR) != 0) break;
            continue;
        }
        if (std::fread(msg, 1, len, f) != len) break;
        st.messages_read++;

        const char type = (char)msg[0];

        if (type == 'R' && len >= 39) {
            uint16_t locate = be16(msg + 1);
            SymbolEntry entry{};
            std::memcpy(entry.symbol, msg + 11, 8);
            trim_symbol(entry.symbol);
            symbols[locate] = entry;
            continue;
        }

        if ((type == 'A' && len >= 36) || (type == 'F' && len >= 40)) {
            uint16_t locate = be16(msg + 1);
            if (!symbol_matches(locate, symbol, symbols, &selected_locate, st.selected_symbol)) {
                st.skipped_messages++;
                continue;
            }

            uint64_t ref = be64(msg + 11);
            uint8_t side = (msg[19] == 'B') ? 0 : 1;
            uint32_t qty = be32(msg + 20);
            uint32_t price = prices.normalize(be32(msg + 32));
            if (qty == 0) {
                st.skipped_messages++;
                continue;
            }

            resting[ref] = RestingOrder{price, qty, side, locate};
            if (!write_order(out, max_orders, &written, Order{ref, price, qty, side, 0, 0})) break;
            st.add_messages++;
            continue;
        }

        if (type == 'D' && len >= 19) {
            uint16_t locate = be16(msg + 1);
            if (!symbol_matches(locate, symbol, symbols, &selected_locate, st.selected_symbol)) {
                st.skipped_messages++;
                continue;
            }
            uint64_t ref = be64(msg + 11);
            auto it = resting.find(ref);
            if (it == resting.end()) {
                st.skipped_messages++;
                continue;
            }
            if (!write_order(out, max_orders, &written, Order{ref, it->second.price, 0, it->second.side, 1, 0})) break;
            resting.erase(it);
            st.cancel_messages++;
            continue;
        }

        if (type == 'X' && len >= 23) {
            uint16_t locate = be16(msg + 1);
            if (!symbol_matches(locate, symbol, symbols, &selected_locate, st.selected_symbol)) {
                st.skipped_messages++;
                continue;
            }
            uint64_t ref = be64(msg + 11);
            uint32_t canceled = be32(msg + 19);
            auto it = resting.find(ref);
            if (it == resting.end()) {
                st.skipped_messages++;
                continue;
            }

            if (canceled >= it->second.qty) {
                if (!write_order(out, max_orders, &written, Order{ref, it->second.price, 0, it->second.side, 1, 0})) break;
                resting.erase(it);
            } else {
                RestingOrder reduced = it->second;
                reduced.qty -= canceled;
                if (!write_order(out, max_orders, &written, Order{ref, it->second.price, 0, it->second.side, 1, 0})) break;
                if (!write_order(out, max_orders, &written, Order{ref, reduced.price, reduced.qty, reduced.side, 0, 0})) break;
                it->second = reduced;
            }
            st.cancel_messages++;
            continue;
        }

        if ((type == 'E' && len >= 31) || (type == 'C' && len >= 36)) {
            uint16_t locate = be16(msg + 1);
            if (!symbol_matches(locate, symbol, symbols, &selected_locate, st.selected_symbol)) {
                st.skipped_messages++;
                continue;
            }
            uint64_t ref = be64(msg + 11);
            uint32_t shares = be32(msg + 19);
            auto it = resting.find(ref);
            if (it == resting.end() || shares == 0) {
                st.skipped_messages++;
                continue;
            }

            uint8_t aggressive_side = it->second.side == 0 ? 1 : 0;
            uint32_t qty = shares > it->second.qty ? it->second.qty : shares;
            if (!write_order(out, max_orders, &written, Order{synthetic_id++, it->second.price, qty, aggressive_side, 0, 0})) break;

            if (shares >= it->second.qty) resting.erase(it);
            else it->second.qty -= shares;
            st.execution_messages++;
            continue;
        }

        if (type == 'U' && len >= 35) {
            uint16_t locate = be16(msg + 1);
            if (!symbol_matches(locate, symbol, symbols, &selected_locate, st.selected_symbol)) {
                st.skipped_messages++;
                continue;
            }
            uint64_t old_ref = be64(msg + 11);
            uint64_t new_ref = be64(msg + 19);
            uint32_t qty = be32(msg + 27);
            uint32_t price = prices.normalize(be32(msg + 31));
            auto it = resting.find(old_ref);
            if (it == resting.end() || qty == 0) {
                st.skipped_messages++;
                continue;
            }

            uint8_t side = it->second.side;
            if (!write_order(out, max_orders, &written, Order{old_ref, it->second.price, 0, side, 1, 0})) break;
            resting.erase(it);
            resting[new_ref] = RestingOrder{price, qty, side, locate};
            if (!write_order(out, max_orders, &written, Order{new_ref, price, qty, side, 0, 0})) break;
            st.replace_messages++;
            continue;
        }

        st.skipped_messages++;
    }

    std::fclose(f);
    st.orders_written = written;
    return written > 0;
}
