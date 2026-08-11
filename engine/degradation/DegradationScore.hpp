#pragma once
#include "DegradationSeverity.hpp"
#include <vector>

enum class SystemRegime : uint8_t {
    HEALTHY = 0,
    DEGRADED = 1,
    CONGESTED = 2,
    JITTER_UNSTABLE = 3,
    RISK_BACKPRESSURE = 4,
    STREAMING_LAG = 5,
    PRE_FAILURE = 6
};

inline const char* system_regime_name(SystemRegime r) {
    switch (r) {
        case SystemRegime::HEALTHY:           return "HEALTHY";
        case SystemRegime::DEGRADED:          return "DEGRADED";
        case SystemRegime::CONGESTED:         return "CONGESTED";
        case SystemRegime::JITTER_UNSTABLE:   return "JITTER_UNSTABLE";
        case SystemRegime::RISK_BACKPRESSURE: return "RISK_BACKPRESSURE";
        case SystemRegime::STREAMING_LAG:     return "STREAMING_LAG";
        case SystemRegime::PRE_FAILURE:       return "PRE_FAILURE";
        default:                              return "UNKNOWN";
    }
}

struct DegradationScore {
    double health_score;
    DegradationSeverity severity;
    double mahalanobis_distance;
    double horizon_seconds;
    SystemRegime regime;
    double attribution[8];
};
