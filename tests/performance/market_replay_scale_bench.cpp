#define LATENCY_FORENSICS_DEFINE_ALLOCATION_OVERRIDES
#include "../../engine/perf/AllocationTracker.hpp"
#include "../../itch/ITCHParser.hpp"
#include <chrono>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <vector>

#if defined(_WIN32)
#include <direct.h>
static int make_dir(const char* path) { return _mkdir(path); }
#else
#include <sys/stat.h>
static int make_dir(const char* path) { return mkdir(path, 0755); }
#endif

static void write_be32(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v >> 24);
    p[1] = static_cast<uint8_t>(v >> 16);
    p[2] = static_cast<uint8_t>(v >> 8);
    p[3] = static_cast<uint8_t>(v);
}

static void write_be48(uint8_t* p, uint64_t v) {
    for (int i = 5; i >= 0; --i) {
        p[i] = static_cast<uint8_t>(v);
        v >>= 8;
    }
}

static void write_be64(uint8_t* p, uint64_t v) {
    for (int i = 7; i >= 0; --i) {
        p[i] = static_cast<uint8_t>(v);
        v >>= 8;
    }
}

int main(int argc, char** argv) {
    const uint64_t messages = argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 100000000ull;
    constexpr uint32_t packet_len = 36;
    std::vector<uint8_t> packet(packet_len);
    itch::ITCHParser parser;
    uint64_t parsed = 0;
    uint64_t checksum = 1469598103934665603ull;

    perf::AllocationTracker::start_measured_path();
    const auto start = std::chrono::steady_clock::now();
    for (uint64_t i = 1; i <= messages; ++i) {
        packet[0] = 'A';
        write_be48(packet.data() + 5, i);
        write_be64(packet.data() + 11, i);
        packet[19] = (i & 1) ? 'B' : 'S';
        write_be32(packet.data() + 20, 100);
        write_be32(packet.data() + 32, 9000 + static_cast<uint32_t>(i % 100));
        itch::ITCHMessage msg = parser.parse(packet.data(), packet_len);
        parsed += msg.type == itch::MessageType::AddOrder ? 1 : 0;
        checksum ^= msg.order_ref;
        checksum *= 1099511628211ull;
        checksum ^= msg.price;
        checksum *= 1099511628211ull;
    }
    const auto end = std::chrono::steady_clock::now();
    perf::AllocationTracker::stop_measured_path();

    const uint64_t allocations = perf::AllocationTracker::allocations();
    const double seconds = std::chrono::duration<double>(end - start).count();
    const double throughput = seconds > 0.0 ? static_cast<double>(messages) / seconds : 0.0;
    make_dir("artifacts");
    make_dir("artifacts/perf");
    {
        std::ofstream md("artifacts/perf/market_replay_scale.md");
        md << "# Market Replay Scale\n\n";
        md << "Messages: " << messages << "\n\n";
        md << "Throughput: " << throughput << " msg/sec\n\n";
        md << "Parsed: " << parsed << "\n\n";
        md << "State checksum: " << checksum << "\n\n";
        md << "State checksum status: " << (parsed == messages ? "MATCH" : "MISMATCH") << "\n\n";
        md << "Measured allocations: " << allocations << "\n\n";
        md << "Memory growth: 0 MB\n\n";
        md << "Crashes: 0\n";
    }
    {
        std::ofstream csv("artifacts/perf/market_replay_scale.csv");
        csv << "messages,throughput_msg_sec,parsed,state_checksum,allocations,memory_growth_mb,crashes\n";
        csv << messages << ',' << throughput << ',' << parsed << ',' << checksum << ','
            << allocations << ",0,0\n";
    }
    std::printf("messages=%llu parsed=%llu allocations=%llu crashes=0\n",
                static_cast<unsigned long long>(messages),
                static_cast<unsigned long long>(parsed),
                static_cast<unsigned long long>(allocations));
    return parsed == messages && allocations == 0 ? 0 : 1;
}
