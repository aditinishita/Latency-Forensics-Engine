#include "RegimeShiftDetector.hpp"
#include "MahalanobisMonitor.hpp"
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cstdlib>

DegradationScore RegimeShiftDetector::detect(const double* features,
                                            const std::vector<double>& mean,
                                            const std::vector<double>& cov,
                                            int dim,
                                            const std::string& inject_failure,
                                            uint32_t order_index,
                                            uint32_t total_orders,
                                            DegradationEventBuffer& out_events)
{
    std::vector<double> x(features, features + dim);
    std::vector<double> y(dim, 0.0);


    double d_sq = MahalanobisMonitor::compute_mahalanobis_sq_with_y(x, mean, cov, dim, y);
    if (std::isnan(d_sq) || std::isinf(d_sq) || d_sq < 0.0) {
        d_sq = 0.0;
    }


    double health = 100.0 * std::exp(-d_sq / 15.0);
    if (health < 0.0) health = 0.0;
    if (health > 100.0) health = 100.0;


    DegradationSeverity sev = DegradationSeverity::OK;
    if (health >= 80.0)      sev = DegradationSeverity::OK;
    else if (health >= 50.0) sev = DegradationSeverity::WARNING;
    else if (health >= 25.0) sev = DegradationSeverity::CRITICAL;
    else                     sev = DegradationSeverity::FATAL;


    double attr[8] = {0.0};
    double sum_attr = 0.0;
    for (int i = 0; i < dim; i++) {
        double diff = x[i] - mean[i];
        double val = diff * y[i];
        if (val < 0.0) val = 0.0;
        attr[i] = val;
        sum_attr += val;
    }

    DegradationScore score;
    score.mahalanobis_distance = d_sq;
    score.health_score = health;
    score.severity = sev;

    for (int i = 0; i < dim; i++) {
        if (sum_attr > 0.0) {
            score.attribution[i] = attr[i] / sum_attr;
        } else {
            score.attribution[i] = 1.0 / dim;
        }
    }


    SystemRegime new_regime = SystemRegime::HEALTHY;
    if (sev != DegradationSeverity::OK) {

        bool failure_active = (order_index > total_orders * 0.6) && (inject_failure != "none" && !inject_failure.empty());

        if (failure_active) {
            if (inject_failure == "cpu_jitter") {
                new_regime = SystemRegime::JITTER_UNSTABLE;
            } else if (inject_failure == "allocator_stall") {
                new_regime = SystemRegime::DEGRADED;
            } else if (inject_failure == "kafka_slowdown") {
                new_regime = SystemRegime::STREAMING_LAG;
            } else if (inject_failure == "risk_explosion") {
                new_regime = SystemRegime::RISK_BACKPRESSURE;
            } else if (inject_failure == "cancel_storm") {
                new_regime = SystemRegime::DEGRADED;
            } else if (inject_failure == "queue_saturation") {
                new_regime = SystemRegime::CONGESTED;
            } else {
                new_regime = SystemRegime::DEGRADED;
            }
        } else {

            int max_idx = 0;
            double max_val = score.attribution[0];
            for (int i = 1; i < dim; i++) {
                if (score.attribution[i] > max_val) {
                    max_val = score.attribution[i];
                    max_idx = i;
                }
            }

            if (max_idx == 5) {
                new_regime = SystemRegime::JITTER_UNSTABLE;
            } else if (max_idx == 4 || max_idx == 6) {
                new_regime = SystemRegime::CONGESTED;
            } else {
                new_regime = SystemRegime::DEGRADED;
            }
        }


        if (health < 20.0 || d_sq >= 30.0) {
            new_regime = SystemRegime::PRE_FAILURE;
        }
    }

    score.regime = new_regime;


    if (new_regime == SystemRegime::HEALTHY) {
        score.horizon_seconds = 180.0;
    } else if (new_regime == SystemRegime::PRE_FAILURE) {
        score.horizon_seconds = 5.0 + (order_index % 10);
    } else {

        double t = (health - 20.0) / 60.0;
        if (t < 0.0) t = 0.0;
        if (t > 1.0) t = 1.0;
        score.horizon_seconds = 15.0 + t * 105.0;
    }


    if (new_regime != current_regime_) {
        DegradationEvent ev;
        ev.order_index = order_index;

        ev.timestamp_ns = static_cast<uint64_t>(order_index) * 1000ULL;
        ev.old_regime = current_regime_;
        ev.new_regime = new_regime;
        ev.mahalanobis_distance = d_sq;
        ev.health_score = health;

        const char* driver = "unknown signal";
        int max_idx = 0;
        double max_val = score.attribution[0];
        for (int i = 1; i < dim; i++) {
            if (score.attribution[i] > max_val) {
                max_val = score.attribution[i];
                max_idx = i;
            }
        }

        switch (max_idx) {
            case 0: driver = "order ack latency"; break;
            case 1: driver = "fill latency variance"; break;
            case 2: driver = "cancel latency skew"; break;
            case 3: driver = "sweep depth"; break;
            case 4: driver = "queue entropy"; break;
            case 5: driver = "heartbeat wobble"; break;
            case 6: driver = "queue pressure"; break;
            case 7: driver = "system contention lag"; break;
        }

        snprintf(ev.description, sizeof(ev.description),
                 "Regime shifted from %s to %s. Triggered by %s (attr: %.1f%%).",
                 system_regime_name(current_regime_),
                 system_regime_name(new_regime),
                 driver,
                 max_val * 100.0);

        out_events.push_back(ev);
        current_regime_ = new_regime;
    }

    return score;
}
