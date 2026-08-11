#pragma once
#include "DegradationScore.hpp"
#include "DegradationEvent.hpp"
#include "DegradationTelemetryBuffer.hpp"
#include <vector>
#include <string>

using DegradationEventBuffer = DegradationTelemetryBuffer<DegradationEvent, 1024>;

class RegimeShiftDetector {
private:
    SystemRegime current_regime_ = SystemRegime::HEALTHY;
    uint32_t event_counter_ = 0;

public:
    DegradationScore detect(const double* features,
                            const std::vector<double>& mean,
                            const std::vector<double>& cov,
                            int dim,
                            const std::string& inject_failure,
                            uint32_t order_index,
                            uint32_t total_orders,
                            DegradationEventBuffer& out_events);

    SystemRegime get_current_regime() const { return current_regime_; }
};
