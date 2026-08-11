#pragma once
#include "MbufDecoder.hpp"
#include "PacketTimestamp.hpp"
#include <cstdint>

namespace network {

struct FeedEvent {
    itch::ITCHMessage message{};
    PacketTimestamp timestamps{};
    const uint8_t* zero_copy_payload = nullptr;
    uint16_t payload_len = 0;
};

class DpdkFeedHandler {
public:
    FeedEvent on_rx(rte_mbuf* mbuf) {
        FeedEvent event{};
        if (!mbuf) return event;
        event.timestamps = PacketTimestampClock::start(mbuf->timestamp);
        DecodedPacket decoded = decoder_.payload(mbuf);
        event.timestamps.payload_tsc = tsc_now();
        decoder_.parse(decoded);
        event.timestamps.decode_tsc = tsc_now();
        event.message = decoded.message;
        event.zero_copy_payload = decoded.payload;
        event.payload_len = decoded.length;
        return event;
    }

private:
    MbufDecoder decoder_;
};

}
