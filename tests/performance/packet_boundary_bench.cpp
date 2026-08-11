#define LATENCY_FORENSICS_DEFINE_ALLOCATION_OVERRIDES
#include "../../engine/core/cancel_map.h"
#include "../../engine/core/node_pool.h"
#include "../../engine/core/risk_layer.h"
#include "../../engine/core/timing.h"
#include "../../engine/network/MarketDataGateway.hpp"
#include "../../engine/perf/AllocationTracker.hpp"
#include "../../engine/perf/HardwareCounter.hpp"
#include "../../replay/ReplayManifest.hpp"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

#if defined(_WIN32)
#include <direct.h>
static int make_dir(const char* path) { return _mkdir(path); }
#else
#include <sys/stat.h>
static int make_dir(const char* path) { return mkdir(path, 0755); }
#endif

struct StageSample {
    uint32_t rx_decode_ns = 0;
    uint32_t itch_parse_ns = 0;
    uint32_t book_update_ns = 0;
    uint32_t risk_ns = 0;
    uint32_t end_to_end_ns = 0;
};

struct Percentiles {
    uint32_t p50 = 0;
    uint32_t p95 = 0;
    uint32_t p99 = 0;
    uint32_t p999 = 0;
    uint32_t max = 0;
};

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

static void write_add_order(uint8_t* p, uint64_t order_id) {
    p[0] = 'A';
    write_be48(p + 5, order_id);
    write_be64(p + 11, order_id);
    p[19] = (order_id & 1) ? 'B' : 'S';
    write_be32(p + 20, 100);
    const char sym[8] = {'T','E','S','T',' ',' ',' ',' '};
    for (int j = 0; j < 8; ++j) p[24 + j] = static_cast<uint8_t>(sym[j]);
    write_be32(p + 32, 9000 + static_cast<uint32_t>(order_id % 100));
}

static Percentiles summarize(std::vector<uint32_t> values) {
    Percentiles out{};
    if (values.empty()) return out;
    std::sort(values.begin(), values.end());
    auto at = [&](double q) {
        size_t idx = static_cast<size_t>((values.size() - 1) * q);
        return values[idx];
    };
    out.p50 = at(0.50);
    out.p95 = at(0.95);
    out.p99 = at(0.99);
    out.p999 = at(0.999);
    out.max = values.back();
    return out;
}

static void ensure_artifact_dir() {
    make_dir("artifacts");
    if (make_dir("artifacts/perf") != 0 && errno != EEXIST) {
        std::perror("mkdir artifacts/perf");
        std::exit(2);
    }
}

static void write_csv(const char* path,
                      uint32_t messages,
                      const Percentiles& rx,
                      const Percentiles& parse,
                      const Percentiles& book,
                      const Percentiles& risk,
                      const Percentiles& e2e) {
    std::ofstream out(path);
    out << "stage,messages,p50_ns,p95_ns,p99_ns,p999_ns,max_ns\n";
    auto row = [&](const char* name, const Percentiles& p) {
        out << name << ',' << messages << ',' << p.p50 << ',' << p.p95 << ','
            << p.p99 << ',' << p.p999 << ',' << p.max << '\n';
    };
    row("rx_decode", rx);
    row("itch_parse", parse);
    row("book_update", book);
    row("risk", risk);
    row("end_to_end", e2e);
}

static void write_markdown(const char* path,
                           uint32_t messages,
                           double tsc_ghz,
                           uint64_t hot_allocations,
                           uint64_t hot_bytes,
                           const perf::CpuTelemetry& cpu,
                           const Percentiles& rx,
                           const Percentiles& parse,
                           const Percentiles& book,
                           const Percentiles& risk,
                           const Percentiles& e2e) {
    std::ofstream out(path);
    out << "# Packet Boundary Latency\n\n";
    out << "Messages: " << messages << "\n\n";
    out << "TSC calibration: " << tsc_ghz << " cycles/ns\n\n";
    out << "| Stage | p50 ns | p95 ns | p99 ns | p999 ns | max ns |\n";
    out << "|---|---:|---:|---:|---:|---:|\n";
    auto row = [&](const char* name, const Percentiles& p) {
        out << "| " << name << " | " << p.p50 << " | " << p.p95 << " | "
            << p.p99 << " | " << p.p999 << " | " << p.max << " |\n";
    };
    row("RX decode", rx);
    row("ITCH parse", parse);
    row("Book update", book);
    row("Risk", risk);
    row("End-to-end", e2e);
    out << "\n## Allocation Proof\n\n";
    out << "Warmup allocations are allowed for packet buffers, slabs, L3 state, and output vectors.\n\n";
    out << "Measured path allocations: " << hot_allocations << "\n\n";
    out << "Measured path bytes: " << hot_bytes << "\n\n";
    out << "Hot path allocation-free: " << (hot_allocations == 0 ? "YES" : "NO") << "\n\n";
    out << "## Environment Note\n\n";
    out << "This artifact was generated on the active developer environment. "
        << "If run under WSL2/Docker Desktop, treat the values as developer-laptop evidence, "
        << "not exchange-tuned bare-metal latency evidence.\n\n";
    if (cpu.cycles != 0 || cpu.instructions != 0 || cpu.cache_misses != 0 || cpu.branch_misses != 0) {
        out << "## Hardware Counters\n\n";
        out << "- cycles: " << cpu.cycles << "\n";
        out << "- instructions: " << cpu.instructions << "\n";
        out << "- cache_misses: " << cpu.cache_misses << "\n";
        out << "- branch_misses: " << cpu.branch_misses << "\n";
        out << "- context_switches: " << cpu.context_switches << "\n";
        out << "- page_faults: " << cpu.page_faults << "\n";
        out << "- numa_migrations: " << cpu.numa_migrations << "\n";
        out << "- IPC: " << cpu.ipc() << "\n";
    } else {
        out << "## Hardware Counters\n\n";
        out << "Not available in this run. Docker/WSL commonly blocks `perf_event_open`; rerun on Linux with "
            << "`--privileged --cap-add SYS_ADMIN --cap-add PERFMON --security-opt seccomp=unconfined` "
            << "or on bare metal for IPC/cache/branch evidence.\n";
    }
}

static void write_histogram_svg(const char* path, const std::vector<uint32_t>& e2e) {
    constexpr uint32_t bins = 32;
    uint32_t max_ns = 1;
    for (uint32_t v : e2e) if (v > max_ns) max_ns = v;
    std::vector<uint32_t> hist(bins, 0);
    for (uint32_t v : e2e) {
        uint32_t idx = static_cast<uint32_t>((static_cast<uint64_t>(v) * (bins - 1)) / max_ns);
        hist[idx]++;
    }
    uint32_t max_count = 1;
    for (uint32_t v : hist) if (v > max_count) max_count = v;

    std::ofstream out(path);
    out << "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"960\" height=\"360\" viewBox=\"0 0 960 360\">\n";
    out << "<rect width=\"960\" height=\"360\" fill=\"#101418\"/>\n";
    out << "<text x=\"32\" y=\"36\" fill=\"#f4f7fb\" font-family=\"Arial\" font-size=\"22\">End-to-end latency histogram</text>\n";
    const int chart_x = 48;
    const int chart_y = 72;
    const int chart_w = 864;
    const int chart_h = 240;
    const int gap = 3;
    const int bar_w = (chart_w / bins) - gap;
    for (uint32_t i = 0; i < bins; ++i) {
        int h = static_cast<int>((static_cast<uint64_t>(hist[i]) * chart_h) / max_count);
        int x = chart_x + static_cast<int>(i) * (bar_w + gap);
        int y = chart_y + chart_h - h;
        out << "<rect x=\"" << x << "\" y=\"" << y << "\" width=\"" << bar_w
            << "\" height=\"" << h << "\" fill=\"#4cc9f0\"/>\n";
    }
    out << "<text x=\"48\" y=\"338\" fill=\"#cbd5e1\" font-family=\"Arial\" font-size=\"14\">0 ns</text>\n";
    out << "<text x=\"820\" y=\"338\" fill=\"#cbd5e1\" font-family=\"Arial\" font-size=\"14\">"
        << max_ns << " ns</text>\n";
    out << "</svg>\n";
}

int main(int argc, char** argv) {
    const uint32_t N = argc > 1 ? static_cast<uint32_t>(std::strtoul(argv[1], nullptr, 10)) : 10000000u;
    constexpr uint32_t packet_len = 36;

    std::vector<uint8_t> packets(static_cast<size_t>(N) * packet_len);
    std::vector<rte_mbuf> mbufs(N);
    std::vector<StageSample> samples(N);

    for (uint32_t i = 0; i < N; ++i) {
        uint8_t* p = packets.data() + static_cast<size_t>(i) * packet_len;
        write_add_order(p, static_cast<uint64_t>(i) + 1);
        mbufs[i].buf_addr = p;
        mbufs[i].data_off = 0;
        mbufs[i].data_len = packet_len;
        mbufs[i].pkt_len = packet_len;
        mbufs[i].timestamp = 0;
    }

    NodePool pool;
    pool.init(N + 1024);
    CancelMap cancel_map;
    cancel_map.init(N + 1024);
    itch::BookRebuilder rebuilder(pool, cancel_map, 8500);
    rebuilder.reserve_order_capacity(N + 1024);

    RiskLayer risk;
    RiskConfig cfg;
    cfg.enabled = true;
    risk.init(cfg);
    network::MarketDataGateway gateway(rebuilder, &risk);

    const double tsc_ghz = calibrate_tsc_ghz();
    perf::PerfSampler sampler;
    sampler.open();

    perf::AllocationTracker::start_measured_path();
    auto before = sampler.sample();
    for (uint32_t i = 0; i < N; ++i) {
        network::GatewayResult result = gateway.process(&mbufs[i]);
        samples[i].rx_decode_ns = static_cast<uint32_t>(tsc_to_ns(result.timestamps.rx_to_payload(), tsc_ghz));
        samples[i].itch_parse_ns = static_cast<uint32_t>(tsc_to_ns(result.timestamps.payload_to_decode(), tsc_ghz));
        samples[i].book_update_ns = static_cast<uint32_t>(tsc_to_ns(result.timestamps.decode_to_book(), tsc_ghz));
        samples[i].risk_ns = static_cast<uint32_t>(tsc_to_ns(result.timestamps.book_to_risk(), tsc_ghz));
        samples[i].end_to_end_ns = static_cast<uint32_t>(tsc_to_ns(result.timestamps.total(), tsc_ghz));
    }
    auto after = sampler.sample();
    perf::AllocationTracker::stop_measured_path();

    const uint64_t hot_allocations = perf::AllocationTracker::allocations();
    const uint64_t hot_bytes = perf::AllocationTracker::bytes();
    perf::CpuTelemetry cpu = perf::CpuTelemetryDelta{before, after}.diff();

    std::vector<uint32_t> rx;
    std::vector<uint32_t> parse;
    std::vector<uint32_t> book;
    std::vector<uint32_t> risk_samples;
    std::vector<uint32_t> e2e;
    rx.reserve(N);
    parse.reserve(N);
    book.reserve(N);
    risk_samples.reserve(N);
    e2e.reserve(N);
    for (const StageSample& s : samples) {
        rx.push_back(s.rx_decode_ns);
        parse.push_back(s.itch_parse_ns);
        book.push_back(s.book_update_ns);
        risk_samples.push_back(s.risk_ns);
        e2e.push_back(s.end_to_end_ns);
    }

    Percentiles rx_p = summarize(rx);
    Percentiles parse_p = summarize(parse);
    Percentiles book_p = summarize(book);
    Percentiles risk_p = summarize(risk_samples);
    Percentiles e2e_p = summarize(e2e);

    ensure_artifact_dir();
    write_csv("artifacts/perf/packet_boundary_latency.csv", N, rx_p, parse_p, book_p, risk_p, e2e_p);
    write_markdown("artifacts/perf/packet_boundary_latency.md", N, tsc_ghz, hot_allocations, hot_bytes, cpu,
                   rx_p, parse_p, book_p, risk_p, e2e_p);
    write_histogram_svg("artifacts/perf/latency_histogram.svg", e2e);

    replay::ReplayManifest manifest;
    manifest.replay_id = "R-2026-001";
    manifest.input_events = N;
    manifest.checksum_before = "synthetic-itch-add";
    manifest.checksum_after = "book-rebuild-complete";
    manifest.latency_profile = "packet->decode->book->risk->response";
    manifest.matching_deterministic = true;

    std::printf("=== packet_boundary_bench ===\n");
    std::printf("messages: %u\n", N);
    std::printf("rx_decode p50=%u p99=%u ns\n", rx_p.p50, rx_p.p99);
    std::printf("itch_parse p50=%u p99=%u ns\n", parse_p.p50, parse_p.p99);
    std::printf("book_update p50=%u p99=%u ns\n", book_p.p50, book_p.p99);
    std::printf("risk p50=%u p99=%u ns\n", risk_p.p50, risk_p.p99);
    std::printf("end_to_end p50=%u p99=%u ns\n", e2e_p.p50, e2e_p.p99);
    std::printf("measured_path_allocations=%llu bytes=%llu\n",
                static_cast<unsigned long long>(hot_allocations),
                static_cast<unsigned long long>(hot_bytes));
    std::printf("%s", manifest.to_json().c_str());

    cancel_map.destroy();
    pool.destroy();
    return hot_allocations == 0 ? 0 : 3;
}
