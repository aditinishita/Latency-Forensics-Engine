#pragma once
#include "post_processor.h"
#include <cstdint>
#include <vector>
#include <cmath>
#include <numeric>
#include <algorithm>

// MetricsAggregator: computes pooled stddev, SNR, and Welch's t-test p-value
// for A/B comparisons across multiple runs.
class MetricsAggregator {
public:
    // Compute pooled standard deviation from two groups of p99 measurements
    static double pooled_stddev(const std::vector<uint64_t>& a,
                                const std::vector<uint64_t>& b) {
        auto var = [](const std::vector<uint64_t>& v) -> double {
            if (v.size() < 2) return 0.0;
            double mean = 0.0;
            for (auto x : v) mean += (double)x;
            mean /= v.size();
            double sum = 0.0;
            for (auto x : v) {
                double d = (double)x - mean;
                sum += d * d;
            }
            return sum / (v.size() - 1);
        };
        double va  = var(a);
        double vb  = var(b);
        double n   = (double)(a.size() + b.size());
        return sqrt((va * a.size() + vb * b.size()) / n);
    }

    // Signal-to-noise ratio: |median_A - median_B| / pooled_stddev
    static double compute_snr(const std::vector<uint64_t>& a,
                               const std::vector<uint64_t>& b) {
        auto med = [](std::vector<uint64_t> v) -> double {
            if (v.empty()) return 0.0;
            std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
            return (double)v[v.size() / 2];
        };
        double psd = pooled_stddev(a, b);
        if (psd < 1.0) return 0.0;
        return std::abs(med(a) - med(b)) / psd;
    }

    // Welch's t-test p-value approximation (two-sided)
    // Returns approximate p-value; < 0.01 is significant
    static double welch_p_value(const std::vector<uint64_t>& a,
                                const std::vector<uint64_t>& b) {
        if (a.size() < 2 || b.size() < 2) return 1.0;

        double mean_a = 0, mean_b = 0;
        for (auto x : a) mean_a += (double)x;
        for (auto x : b) mean_b += (double)x;
        mean_a /= a.size();
        mean_b /= b.size();

        double var_a = 0, var_b = 0;
        for (auto x : a) { double d = (double)x - mean_a; var_a += d * d; }
        for (auto x : b) { double d = (double)x - mean_b; var_b += d * d; }
        var_a /= (a.size() - 1);
        var_b /= (b.size() - 1);

        double se_a = var_a / a.size();
        double se_b = var_b / b.size();
        double se   = sqrt(se_a + se_b);
        if (se < 1.0) return 1.0;

        double t   = std::abs(mean_a - mean_b) / se;
        // Approximate p-value using normal distribution approximation for large df
        // p ≈ 2 * (1 - Phi(t)) where Phi is the standard normal CDF
        // Using erfc approximation
        double p = std::erfc(t / sqrt(2.0));
        return p;
    }

    // Returns true if the difference is statistically significant
    static bool is_significant(double snr, double welch_p) {
        return snr > 2.0 && welch_p < 0.01;
    }

    // Compute median of a vector (non-destructive)
    static uint64_t median(std::vector<uint64_t> v) {
        if (v.empty()) return 0;
        std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
        return v[v.size() / 2];
    }
};
