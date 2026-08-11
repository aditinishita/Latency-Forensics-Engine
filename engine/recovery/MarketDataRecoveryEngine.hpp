#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace recovery {

enum class FeedState : uint8_t {
    Running,
    BookStopped,
    Replaying,
    Recovered,
    Corrupt,
};

struct PacketEnvelope {
    uint64_t seq = 0;
    uint32_t checksum = 0;
    const uint8_t* payload = nullptr;
    uint16_t len = 0;
};

struct RecoveryRequest {
    uint64_t from_seq = 0;
    uint64_t to_seq = 0;
};

struct RecoveryStats {
    uint64_t packets_seen = 0;
    uint64_t gaps_detected = 0;
    uint64_t duplicate_packets = 0;
    uint64_t recovered_gaps = 0;
    uint64_t checksum_failures = 0;
    uint64_t book_corruption = 0;
};

class MarketDataRecoveryEngine {
public:
    explicit MarketDataRecoveryEngine(uint64_t first_seq = 1) : expected_seq_(first_seq) {}

    FeedState on_packet(const PacketEnvelope& packet) {
        stats_.packets_seen++;
        if (packet.seq < expected_seq_) {
            stats_.duplicate_packets++;
            return state_;
        }
        if (packet.seq > expected_seq_) {
            stats_.gaps_detected++;
            requests_.push_back({expected_seq_, packet.seq - 1});
            state_ = FeedState::BookStopped;
            return state_;
        }
        expected_seq_++;
        if (state_ == FeedState::Recovered) state_ = FeedState::Running;
        return state_;
    }

    FeedState apply_replay_packet(const PacketEnvelope& packet) {
        if (requests_.empty()) return state_;
        RecoveryRequest& req = requests_.front();
        if (packet.seq < req.from_seq || packet.seq > req.to_seq) return state_;
        replayed_.push_back(packet.seq);
        if (replayed_.size() == req.to_seq - req.from_seq + 1) {
            stats_.recovered_gaps++;
            requests_.erase(requests_.begin());
            replayed_.clear();
            state_ = requests_.empty() ? FeedState::Recovered : FeedState::Replaying;
        } else {
            state_ = FeedState::Replaying;
        }
        return state_;
    }

    void mark_corrupt() {
        stats_.book_corruption++;
        state_ = FeedState::Corrupt;
    }

    uint64_t expected_seq() const { return expected_seq_; }
    FeedState state() const { return state_; }
    const RecoveryStats& stats() const { return stats_; }
    const std::vector<RecoveryRequest>& requests() const { return requests_; }

private:
    uint64_t expected_seq_ = 1;
    FeedState state_ = FeedState::Running;
    RecoveryStats stats_{};
    std::vector<RecoveryRequest> requests_;
    std::vector<uint64_t> replayed_;
};

}
