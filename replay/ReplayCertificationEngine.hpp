#pragma once
#include "ReplayManifest.hpp"
#include <cstdint>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

namespace replay {

struct ReplayCertificationResult {
    uint64_t events = 0;
    uint32_t runs = 0;
    bool deterministic = false;
    std::string state_hash;
    std::vector<std::string> output_hashes;

    std::string to_json() const {
        std::ostringstream os;
        os << "{\n";
        os << "  \"events\": " << events << ",\n";
        os << "  \"runs\": " << runs << ",\n";
        os << "  \"deterministic\": " << (deterministic ? "true" : "false") << ",\n";
        os << "  \"state_hash\": \"" << state_hash << "\"\n";
        os << "}\n";
        return os.str();
    }
};

class ReplayCertificationEngine {
public:
    using ReplayRun = std::function<std::string(uint32_t run_index)>;

    ReplayCertificationResult certify(uint64_t events, uint32_t runs, ReplayRun run) const {
        ReplayCertificationResult result{};
        result.events = events;
        result.runs = runs;
        for (uint32_t i = 0; i < runs; ++i) result.output_hashes.push_back(run(i));
        result.deterministic = true;
        for (size_t i = 1; i < result.output_hashes.size(); ++i) {
            if (result.output_hashes[i] != result.output_hashes[0]) result.deterministic = false;
        }
        result.state_hash = result.output_hashes.empty() ? "" : result.output_hashes[0];
        return result;
    }
};

}
