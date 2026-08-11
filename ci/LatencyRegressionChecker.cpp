#include "DistributionComparator.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace {

struct StageMetrics {
    double p50 = 0.0;
    double p95 = 0.0;
    double p99 = 0.0;
    double p999 = 0.0;
};

double read_number_after(const std::string& text, const std::string& key, double fallback = 0.0) {
    const size_t key_pos = text.find(key);
    if (key_pos == std::string::npos) return fallback;
    const size_t colon = text.find(':', key_pos);
    if (colon == std::string::npos) return fallback;
    size_t start = text.find_first_of("-0123456789.", colon + 1);
    if (start == std::string::npos) return fallback;
    size_t end = text.find_first_not_of("0123456789.-", start);
    return std::strtod(text.substr(start, end - start).c_str(), nullptr);
}

std::string read_file(const std::string& path) {
    std::ifstream in(path);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::map<std::string, StageMetrics> read_csv(const std::string& path) {
    std::ifstream in(path);
    std::map<std::string, StageMetrics> out;
    std::string line;
    std::getline(in, line);
    while (std::getline(in, line)) {
        std::stringstream ss(line);
        std::string cell;
        std::vector<std::string> cells;
        while (std::getline(ss, cell, ',')) cells.push_back(cell);
        if (cells.size() < 6) continue;
        StageMetrics m{};
        m.p50 = std::strtod(cells[2].c_str(), nullptr);
        m.p95 = std::strtod(cells[3].c_str(), nullptr);
        m.p99 = std::strtod(cells[4].c_str(), nullptr);
        m.p999 = std::strtod(cells[5].c_str(), nullptr);
        out[cells[0]] = m;
    }
    return out;
}

StageMetrics read_baseline_stage(const std::string& json, const std::string& stage) {
    StageMetrics m{};
    const size_t pos = json.find("\"" + stage + "\"");
    if (pos == std::string::npos) return m;
    const size_t end = json.find('}', pos);
    const std::string block = json.substr(pos, end - pos);
    m.p50 = read_number_after(block, "p50_ns");
    m.p95 = read_number_after(block, "p95_ns");
    m.p99 = read_number_after(block, "p99_ns");
    m.p999 = read_number_after(block, "p999_ns");
    return m;
}

double regression_pct(double old_value, double new_value) {
    if (old_value <= 0.0) return 0.0;
    return 100.0 * (new_value - old_value) / old_value;
}

}

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "usage: LatencyRegressionChecker <baseline_latency.json> <packet_boundary_latency.csv> [report.md]\n";
        return 2;
    }

    const std::string baseline_json = read_file(argv[1]);
    const auto current = read_csv(argv[2]);
    const double max_regression = read_number_after(baseline_json, "max_regression_pct", 10.0);
    const double max_tail_regression = read_number_after(baseline_json, "max_tail_regression_pct", 15.0);

    std::ostream* out = &std::cout;
    std::ofstream report;
    if (argc >= 4) {
        report.open(argv[3]);
        out = &report;
    }

    bool pass = true;
    *out << "# Latency Distribution Regression Report\n\n";
    *out << "| Stage | p50 | p99 | p999 | Status |\n";
    *out << "|---|---:|---:|---:|---|\n";

    for (const char* stage : {"rx_decode", "itch_parse", "book_update", "risk", "end_to_end"}) {
        StageMetrics base = read_baseline_stage(baseline_json, stage);
        auto it = current.find(stage);
        if (it == current.end()) {
            pass = false;
            *out << "| " << stage << " | missing | missing | missing | FAIL |\n";
            continue;
        }
        const StageMetrics now = it->second;
        const double p50_reg = regression_pct(base.p50, now.p50);
        const double p99_reg = regression_pct(base.p99, now.p99);
        const double p999_reg = regression_pct(base.p999, now.p999);
        const bool stage_pass = p50_reg <= max_regression &&
                                p99_reg <= max_regression &&
                                p999_reg <= max_tail_regression;
        pass = pass && stage_pass;
        *out << "| " << stage << " | " << base.p50 << " -> " << now.p50
             << " (" << p50_reg << "%) | " << base.p99 << " -> " << now.p99
             << " (" << p99_reg << "%) | " << base.p999 << " -> " << now.p999
             << " (" << p999_reg << "%) | " << (stage_pass ? "PASS" : "FAIL") << " |\n";
    }

    *out << "\nCI STATUS: " << (pass ? "PASSED" : "FAILED") << "\n";
    return pass ? 0 : 1;
}
