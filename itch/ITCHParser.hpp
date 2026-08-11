#pragma once
#include "../engine/core/order.h"
#include <cstdint>
#include <cstring>

namespace itch {

enum class MessageType : uint8_t {
    Unknown = 0,
    AddOrder,
    Modify,
    Cancel,
    Execute,
    Trade,
};

struct ITCHMessage {
    MessageType type = MessageType::Unknown;
    uint64_t order_ref = 0;
    uint64_t executed_order_ref = 0;
    uint64_t timestamp_ns = 0;
    uint32_t price = 0;
    uint32_t quantity = 0;
    uint8_t side = 0;
    char symbol[9] = {};
};

inline uint16_t be16(const uint8_t* p) {
    return static_cast<uint16_t>((p[0] << 8) | p[1]);
}

inline uint32_t be32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) |
           static_cast<uint32_t>(p[3]);
}

inline uint64_t be48(const uint8_t* p) {
    uint64_t v = 0;
    for (int i = 0; i < 6; ++i) v = (v << 8) | p[i];
    return v;
}

inline uint64_t be64(const uint8_t* p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v = (v << 8) | p[i];
    return v;
}

class ITCHParser {
public:
    ITCHMessage parse(const uint8_t* payload, uint16_t len) const {
        ITCHMessage msg{};
        if (!payload || len == 0) return msg;

        const char type = static_cast<char>(payload[0]);
        switch (type) {
            case 'A':
            case 'F':
                if (len < 36) return msg;
                msg.type = MessageType::AddOrder;
                msg.timestamp_ns = be48(payload + 5);
                msg.order_ref = be64(payload + 11);
                msg.side = payload[19] == 'B' ? 0 : 1;
                msg.quantity = be32(payload + 20);
                std::memcpy(msg.symbol, payload + 24, 8);
                msg.symbol[8] = '\0';
                msg.price = be32(payload + 32);
                return msg;
            case 'U':
                if (len < 35) return msg;
                msg.type = MessageType::Modify;
                msg.timestamp_ns = be48(payload + 5);
                msg.order_ref = be64(payload + 11);
                msg.executed_order_ref = be64(payload + 19);
                msg.quantity = be32(payload + 27);
                msg.price = be32(payload + 31);
                return msg;
            case 'X':
                if (len < 23) return msg;
                msg.type = MessageType::Cancel;
                msg.timestamp_ns = be48(payload + 5);
                msg.order_ref = be64(payload + 11);
                msg.quantity = be32(payload + 19);
                return msg;
            case 'E':
            case 'C':
                if (len < 31) return msg;
                msg.type = MessageType::Execute;
                msg.timestamp_ns = be48(payload + 5);
                msg.order_ref = be64(payload + 11);
                msg.quantity = be32(payload + 19);
                return msg;
            case 'P':
                if (len < 44) return msg;
                msg.type = MessageType::Trade;
                msg.timestamp_ns = be48(payload + 5);
                msg.order_ref = be64(payload + 11);
                msg.side = payload[19] == 'B' ? 0 : 1;
                msg.quantity = be32(payload + 20);
                std::memcpy(msg.symbol, payload + 24, 8);
                msg.symbol[8] = '\0';
                msg.price = be32(payload + 32);
                return msg;
            default:
                return msg;
        }
    }

    Order to_order(const ITCHMessage& msg, uint32_t min_price = 8500) const {
        Order o{};
        o.id = msg.order_ref;
        o.price = msg.price == 0 ? min_price : msg.price;
        o.quantity = msg.quantity;
        o.side = msg.side;
        o.type = msg.type == MessageType::Cancel ? 1 : 0;
        return o;
    }
};

}
