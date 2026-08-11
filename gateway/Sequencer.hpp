#pragma once
#include <cstdint>
#include <unordered_set>

namespace gateway {

enum class SequenceStatus : uint8_t {
    Accepted,
    Duplicate,
    Gap,
    Stale,
};

struct SequenceResult {
    SequenceStatus status = SequenceStatus::Accepted;
    uint64_t expected = 0;
    uint64_t received = 0;
};

class Sequencer {
public:
    explicit Sequencer(uint64_t first_expected = 1) : next_expected_(first_expected) {}

    SequenceResult accept(uint64_t seq) {
        if (seen_.find(seq) != seen_.end()) return {SequenceStatus::Duplicate, next_expected_, seq};
        if (seq < next_expected_) return {SequenceStatus::Stale, next_expected_, seq};
        if (seq > next_expected_) {
            seen_.insert(seq);
            return {SequenceStatus::Gap, next_expected_, seq};
        }
        seen_.insert(seq);
        while (seen_.find(next_expected_) != seen_.end()) next_expected_++;
        return {SequenceStatus::Accepted, next_expected_, seq};
    }

    uint64_t next_expected() const { return next_expected_; }

private:
    uint64_t next_expected_;
    std::unordered_set<uint64_t> seen_;
};

}
