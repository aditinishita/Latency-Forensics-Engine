#pragma once
#include "../core/timing.h"
#include <cstdint>

namespace network {

struct PacketTimestamp {
    uint64_t nic_rx_tsc = 0;
    uint64_t payload_tsc = 0;
    uint64_t decode_tsc = 0;
    uint64_t book_tsc = 0;
    uint64_t risk_tsc = 0;
    uint64_t response_tsc = 0;

    uint64_t rx_to_payload() const { return payload_tsc - nic_rx_tsc; }
    uint64_t payload_to_decode() const { return decode_tsc - payload_tsc; }
    uint64_t decode_to_book() const { return book_tsc - decode_tsc; }
    uint64_t book_to_risk() const { return risk_tsc - book_tsc; }
    uint64_t risk_to_response() const { return response_tsc - risk_tsc; }
    uint64_t total() const { return response_tsc - nic_rx_tsc; }
};

class PacketTimestampClock {
public:
    static PacketTimestamp start(uint64_t nic_rx_tsc = 0) {
        PacketTimestamp ts{};
        ts.nic_rx_tsc = nic_rx_tsc ? nic_rx_tsc : tsc_now();
        return ts;
    }
};

}
