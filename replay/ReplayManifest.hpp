#pragma once
#include <cstdint>
#include <string>
#include <sstream>

namespace replay {

struct ReplayManifest {
    std::string replay_id;
    uint64_t input_events = 0;
    std::string checksum_before;
    std::string checksum_after;
    std::string latency_profile;
    bool matching_deterministic = false;

    std::string to_json() const {
        std::ostringstream os;
        os << "{\n";
        os << "  \"replay_id\": \"" << replay_id << "\",\n";
        os << "  \"input_events\": " << input_events << ",\n";
        os << "  \"checksum_before\": \"" << checksum_before << "\",\n";
        os << "  \"checksum_after\": \"" << checksum_after << "\",\n";
        os << "  \"latency_profile\": \"" << latency_profile << "\",\n";
        os << "  \"matching_deterministic\": " << (matching_deterministic ? "true" : "false") << "\n";
        os << "}\n";
        return os.str();
    }
};

}
