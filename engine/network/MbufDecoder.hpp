#pragma once
#include "../../itch/ITCHParser.hpp"
#include <cstdint>

#if defined(__has_include)
#if __has_include(<rte_mbuf.h>)
#include <rte_mbuf.h>
#define LATENCY_FORENSICS_HAS_DPDK 1
#endif
#endif

#ifndef LATENCY_FORENSICS_HAS_DPDK
struct rte_mbuf {
    void* buf_addr = nullptr;
    uint16_t data_off = 0;
    uint16_t data_len = 0;
    uint32_t pkt_len = 0;
    uint64_t timestamp = 0;
};
#define rte_pktmbuf_mtod(m, t) reinterpret_cast<t>(reinterpret_cast<uint8_t*>((m)->buf_addr) + (m)->data_off)
#endif

namespace network {

struct DecodedPacket {
    const uint8_t* payload = nullptr;
    uint16_t length = 0;
    itch::ITCHMessage message{};
};

class MbufDecoder {
public:
    DecodedPacket payload(const rte_mbuf* mbuf) const {
        DecodedPacket out{};
        if (!mbuf) return out;
        out.payload = rte_pktmbuf_mtod(mbuf, const uint8_t*);
        out.length = mbuf->data_len;
        return out;
    }

    void parse(DecodedPacket& packet) const {
        packet.message = parser_.parse(packet.payload, packet.length);
    }

    DecodedPacket decode(const rte_mbuf* mbuf) const {
        DecodedPacket out = payload(mbuf);
        parse(out);
        return out;
    }

private:
    itch::ITCHParser parser_;
};

}
