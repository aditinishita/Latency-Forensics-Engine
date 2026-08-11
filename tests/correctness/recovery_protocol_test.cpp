#include "../../engine/recovery/MarketDataRecoveryEngine.hpp"
#include <cstdio>

int main() {
    recovery::MarketDataRecoveryEngine engine(100);

    engine.on_packet({100, 0, nullptr, 0});
    engine.on_packet({101, 0, nullptr, 0});
    recovery::FeedState stopped = engine.on_packet({104, 0, nullptr, 0});
    if (stopped != recovery::FeedState::BookStopped) {
        std::printf("expected book stop on sequence gap\n");
        return 1;
    }

    engine.apply_replay_packet({102, 0, nullptr, 0});
    recovery::FeedState recovered = engine.apply_replay_packet({103, 0, nullptr, 0});
    if (recovered != recovery::FeedState::Recovered) {
        std::printf("expected recovered state after replay packets\n");
        return 1;
    }

    const recovery::RecoveryStats& stats = engine.stats();
    std::printf("packets_seen=%llu gaps=%llu recovered=%llu corruption=%llu\n",
                static_cast<unsigned long long>(stats.packets_seen),
                static_cast<unsigned long long>(stats.gaps_detected),
                static_cast<unsigned long long>(stats.recovered_gaps),
                static_cast<unsigned long long>(stats.book_corruption));

    return stats.gaps_detected == 1 && stats.recovered_gaps == 1 && stats.book_corruption == 0 ? 0 : 2;
}
