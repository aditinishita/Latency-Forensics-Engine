#pragma once
#include "DegradationScore.hpp"
#include <cstdint>

struct DegradationEvent {
    uint32_t order_index;
    uint64_t timestamp_ns;
    SystemRegime old_regime;
    SystemRegime new_regime;
    double mahalanobis_distance;
    double health_score;
    char description[128];
};
