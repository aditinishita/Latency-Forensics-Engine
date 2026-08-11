#pragma once
#include <cstdint>

enum class DegradationSeverity : uint8_t {
    OK = 0,
    WARNING = 1,
    CRITICAL = 2,
    FATAL = 3
};

inline const char* severity_name(DegradationSeverity s) {
    switch (s) {
        case DegradationSeverity::OK:       return "OK";
        case DegradationSeverity::WARNING:  return "WARNING";
        case DegradationSeverity::CRITICAL: return "CRITICAL";
        case DegradationSeverity::FATAL:    return "FATAL";
        default:                            return "UNKNOWN";
    }
}
