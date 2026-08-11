#include "../../engine/book/FastBook.hpp"
#include "../../engine/core/timing.h"
#include "../../engine/protocol/BinaryFastProtocol.hpp"
#include "../../engine/queue/SpscRing.hpp"
#include "../../engine/risk/BranchHints.hpp"
#include "../../engine/runtime/CpuAffinity.hpp"
#include "../../engine/simd/SimdDecoder.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <vector>

namespace {

constexpr uint32_t kOrders = 2000000;
constexpr uint32_t kBatch = 1000;
constexpr uint32_t kMidPrice = 10000;
constexpr uint32_t kMaxQty = 10000;
constexpr uint64_t kMaxNotional = 500000000ULL;

bool risk_reject(const ultra::FastOrder& order) noexcept {
    if (unlikely(order.quantity == 0 || order.quantity > kMaxQty)) {
        return true;
    }
    if (unlikely(static_cast<uint64_t>(order.quantity) * order.price > kMaxNotional)) {
        return true;
    }
    return false;
}

uint64_t percentile(std::vector<uint64_t>& values, double pct) {
    std::sort(values.begin(), values.end());
    const size_t idx = static_cast<size_t>((values.size() - 1) * pct);
    return values[idx];
}

}

int main() {
    const double tsc_ghz = calibrate_tsc_ghz();
    auto affinity = ultra::CpuAffinity::pin_current_thread(3);

    std::vector<ultra::BinaryFastPacket> packets(kOrders);
    for (uint32_t i = 0; i < kOrders; ++i) {
        packets[i] = {
            static_cast<uint64_t>(i + 1),
            (i & 1) == 0 ? kMidPrice + 1 : kMidPrice - 1,
            10 + (i & 7),
            static_cast<uint8_t>(i & 1),
            0,
            0,
            1,
            i + 1
        };
    }

    ultra::SpscRing<ultra::BinaryFastPacket, 4096> ring;
    ultra::FastBook<> book;
    book.reset();
    book.seed_inside(kMidPrice, 1000000);

    for (uint32_t i = 0; i < 10000; ++i) {
        const auto order = ultra::SimdDecoder::decode(&packets[i]);
        if (likely(!risk_reject(order))) {
            book.apply(order.side, order.price, static_cast<int32_t>(order.quantity));
        }
    }

    std::vector<uint64_t> cycles_per_order;
    cycles_per_order.reserve(kOrders / kBatch);

    uint64_t checksum = 0;
    uint32_t rejected = 0;
    for (uint32_t base = 0; base < kOrders; base += kBatch) {
        const uint64_t start = tsc_now();
        for (uint32_t i = 0; i < kBatch; ++i) {
            const auto& packet = packets[base + i];
            while (!ring.push(packet)) {}

            ultra::BinaryFastPacket dequeued{};
            while (!ring.pop(dequeued)) {}

            const auto order = ultra::SimdDecoder::decode(&dequeued);
            if (unlikely(risk_reject(order))) {
                ++rejected;
                continue;
            }
            book.apply(order.side, order.price, static_cast<int32_t>(order.quantity));
            checksum += book.best_bid_qty() + book.best_ask_qty();
        }
        const uint64_t end = tsc_now();
        cycles_per_order.push_back((end - start) / kBatch);
        ultra::CpuAffinity::sample(affinity);
    }

    auto p50_cycles = percentile(cycles_per_order, 0.50);
    auto p99_cycles = percentile(cycles_per_order, 0.99);
    auto p999_cycles = percentile(cycles_per_order, 0.999);

    const uint64_t p50_ns = tsc_to_ns(p50_cycles, tsc_ghz);
    const uint64_t p99_ns = tsc_to_ns(p99_cycles, tsc_ghz);
    const uint64_t p999_ns = tsc_to_ns(p999_cycles, tsc_ghz);

    std::printf("=== ultra_low_latency_core_mode ===\n");
    std::printf("Mode: proprietary binary feed -> SIMD decode -> SPSC ring -> FastBook -> risk\n");
    std::printf("CPU isolation: %s\n", affinity.isolation_requested ? "YES" : "NO");
    std::printf("Core pinned: %s CPU %d\n", affinity.pinned ? "YES" : "NO", affinity.requested_cpu);
    std::printf("Scheduler migration: %llu\n", static_cast<unsigned long long>(affinity.scheduler_migrations));
    std::printf("TSC: %.3f GHz, N: %u, batch: %u\n", tsc_ghz, kOrders, kBatch);
    std::printf("p50  : %llu cycles/order (%llu ns)\n", static_cast<unsigned long long>(p50_cycles), static_cast<unsigned long long>(p50_ns));
    std::printf("p99  : %llu cycles/order (%llu ns)\n", static_cast<unsigned long long>(p99_cycles), static_cast<unsigned long long>(p99_ns));
    std::printf("p999 : %llu cycles/order (%llu ns)\n", static_cast<unsigned long long>(p999_cycles), static_cast<unsigned long long>(p999_ns));
    std::printf("rejects: %u\n", rejected);
    std::printf("checksum: %llu\n", static_cast<unsigned long long>(checksum));

    std::ofstream report("artifacts/perf/cycles_per_order.md");
    report << "# Ultra Low Latency Core Cycles Per Order\n\n";
    report << "| Stage | Cycles/order |\n";
    report << "|---|---:|\n";
    report << "| Decode + SPSC + FastBook + Risk | " << p50_cycles << " |\n";
    report << "| p99 batch envelope | " << p99_cycles << " |\n";
    report << "| p99.9 batch envelope | " << p999_cycles << " |\n\n";
    report << "CPU isolation: " << (affinity.isolation_requested ? "YES" : "NO") << "\n";
    report << "Core pinned: " << (affinity.pinned ? "YES" : "NO") << " CPU " << affinity.requested_cpu << "\n";
    report << "Scheduler migration: " << affinity.scheduler_migrations << "\n";

    return 0;
}
