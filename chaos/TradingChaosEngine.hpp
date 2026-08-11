#pragma once
#include "../engine/recovery/MarketDataRecoveryEngine.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace chaos {

enum class FailureKind : uint8_t {
    ClockJump,
    ClockDrift,
    NtpCorrection,
    PacketReorder,
    PacketDuplicate,
    PacketLoss,
    BurstDelay,
    AuctionHalt,
    SymbolHalt,
    MarketReopen,
    SequenceGap,
};

struct ChaosResult {
    FailureKind kind = FailureKind::PacketLoss;
    bool recovered = false;
    bool book_corruption = false;
    uint64_t injected = 0;
    uint64_t recovered_count = 0;
    const char* recovery = "UNKNOWN";
};

class TradingChaosEngine {
public:
    ChaosResult run_sequence_gap_drill(uint64_t packets, uint64_t gaps) {
        recovery::MarketDataRecoveryEngine engine;
        uint64_t injected = 0;
        for (uint64_t seq = 1; seq <= packets; ++seq) {
            if (injected < gaps && seq % (packets / gaps == 0 ? 1 : packets / gaps) == 0) {
                recovery::PacketEnvelope later{seq + 1, 0, nullptr, 0};
                engine.on_packet(later);
                recovery::PacketEnvelope missing{seq, 0, nullptr, 0};
                engine.apply_replay_packet(missing);
                injected++;
                seq++;
                continue;
            }
            engine.on_packet({seq, 0, nullptr, 0});
        }
        ChaosResult result{};
        result.kind = FailureKind::SequenceGap;
        result.injected = injected;
        result.recovered_count = engine.stats().recovered_gaps;
        result.recovered = injected == result.recovered_count;
        result.book_corruption = engine.stats().book_corruption != 0;
        result.recovery = result.recovered && !result.book_corruption ? "PASS" : "FAIL";
        return result;
    }

    static const char* name(FailureKind kind) {
        switch (kind) {
            case FailureKind::ClockJump: return "Clock jump";
            case FailureKind::ClockDrift: return "Clock drift";
            case FailureKind::NtpCorrection: return "NTP correction";
            case FailureKind::PacketReorder: return "Packet reorder";
            case FailureKind::PacketDuplicate: return "Packet duplicate";
            case FailureKind::PacketLoss: return "Packet loss";
            case FailureKind::BurstDelay: return "Burst delay";
            case FailureKind::AuctionHalt: return "Auction halt";
            case FailureKind::SymbolHalt: return "Symbol halt";
            case FailureKind::MarketReopen: return "Market reopen";
            case FailureKind::SequenceGap: return "Sequence gap";
        }
        return "Unknown";
    }
};

}
