#pragma once
#include "Sequencer.hpp"
#include <cstdint>
#include <vector>

namespace gateway {

struct ReplayRequest {
    uint64_t from_seq = 0;
    uint64_t to_seq = 0;
};

class SessionManager {
public:
    explicit SessionManager(uint64_t first_seq = 1) : sequencer_(first_seq) {}

    SequenceResult on_inbound(uint64_t seq) {
        SequenceResult result = sequencer_.accept(seq);
        if (result.status == SequenceStatus::Gap) {
            replay_requests_.push_back({result.expected, result.received - 1});
        }
        return result;
    }

    const std::vector<ReplayRequest>& replay_requests() const { return replay_requests_; }
    uint64_t next_ack() const { return sequencer_.next_expected(); }

private:
    Sequencer sequencer_;
    std::vector<ReplayRequest> replay_requests_;
};

}
