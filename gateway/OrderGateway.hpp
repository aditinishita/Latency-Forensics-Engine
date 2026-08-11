#pragma once
#include "../engine/core/order.h"
#include "SessionManager.hpp"
#include <cstdint>

namespace gateway {

struct InboundOrder {
    uint64_t seq = 0;
    Order order{};
};

struct GatewayAck {
    uint64_t ack = 0;
    SequenceStatus status = SequenceStatus::Accepted;
    bool accepted = false;
};

class OrderGateway {
public:
    explicit OrderGateway(uint64_t first_seq = 1) : session_(first_seq) {}

    GatewayAck accept(const InboundOrder& inbound) {
        SequenceResult seq = session_.on_inbound(inbound.seq);
        return {session_.next_ack(), seq.status, seq.status == SequenceStatus::Accepted};
    }

    const SessionManager& session() const { return session_; }

private:
    SessionManager session_;
};

}
