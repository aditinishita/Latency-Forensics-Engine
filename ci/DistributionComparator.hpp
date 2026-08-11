#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace ci {

struct DistributionStats {
    double ks_distance = 0.0;
    double wasserstein_ns = 0.0;
    double tail_divergence_pct = 0.0;
};

class DistributionComparator {
public:
    static DistributionStats compare(std::vector<uint32_t> old_samples,
                                     std::vector<uint32_t> new_samples,
                                     double tail_quantile = 0.9999) {
        DistributionStats out{};
        if (old_samples.empty() || new_samples.empty()) return out;

        std::sort(old_samples.begin(), old_samples.end());
        std::sort(new_samples.begin(), new_samples.end());
        out.ks_distance = ks(old_samples, new_samples);
        out.wasserstein_ns = wasserstein(old_samples, new_samples);

        const uint32_t old_tail = quantile(old_samples, tail_quantile);
        const uint32_t new_tail = quantile(new_samples, tail_quantile);
        if (old_tail > 0) {
            out.tail_divergence_pct =
                100.0 * (static_cast<double>(new_tail) - static_cast<double>(old_tail)) /
                static_cast<double>(old_tail);
        }
        return out;
    }

    static uint32_t quantile(const std::vector<uint32_t>& sorted, double q) {
        if (sorted.empty()) return 0;
        const double clamped = std::max(0.0, std::min(1.0, q));
        const size_t idx = static_cast<size_t>((sorted.size() - 1) * clamped);
        return sorted[idx];
    }

private:
    static double ks(const std::vector<uint32_t>& a, const std::vector<uint32_t>& b) {
        size_t i = 0;
        size_t j = 0;
        double max_diff = 0.0;
        while (i < a.size() && j < b.size()) {
            const uint32_t x = std::min(a[i], b[j]);
            while (i < a.size() && a[i] <= x) ++i;
            while (j < b.size() && b[j] <= x) ++j;
            const double cdf_a = static_cast<double>(i) / static_cast<double>(a.size());
            const double cdf_b = static_cast<double>(j) / static_cast<double>(b.size());
            max_diff = std::max(max_diff, std::fabs(cdf_a - cdf_b));
        }
        return max_diff;
    }

    static double wasserstein(const std::vector<uint32_t>& a, const std::vector<uint32_t>& b) {
        const size_t n = std::min(a.size(), b.size());
        if (n == 0) return 0.0;
        double total = 0.0;
        for (size_t i = 0; i < n; ++i) {
            total += std::fabs(static_cast<double>(a[i]) - static_cast<double>(b[i]));
        }
        return total / static_cast<double>(n);
    }
};

}
