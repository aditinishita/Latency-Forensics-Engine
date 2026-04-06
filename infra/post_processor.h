#pragma once
#include "../engine/core/latency_record.h"
#include "../engine/core/timing.h"
#include <cstdint>
#include <vector>
#include <algorithm>

struct LatencyStats {
    uint64_t p50_ns;
    uint64_t p90_ns;
    uint64_t p99_ns;
    uint64_t p999_ns;
    uint64_t max_ns;
    uint64_t p99_queue_ns;    // p99 of queue_wait component only
    uint64_t p99_match_ns;    // p99 of match_latency component only
    uint64_t p99_publish_ns;  // p99 of publish_latency component only
    double   stability_ratio; // max(first-half-p99, second-half-p99) / min; > 1.15 = unstable
};

class PostProcessor {
public:
    const PackedLatencyRecord* records_;
    uint32_t                   n_;
    double                     tsc_ghz_;

    void init(const PackedLatencyRecord* recs, uint32_t n, double ghz) {
        records_ = recs;
        n_       = n;
        tsc_ghz_ = ghz;
    }

    LatencyStats compute_percentiles() {
        std::vector<uint64_t> totals(n_), q_waits(n_), matches(n_), pubs(n_);
        for (uint32_t i = 0; i < n_; i++) {
            const auto& r = records_[i];
            totals[i]   = tsc_to_ns(r.ingress_to_queue + r.queue_wait + r.match_latency + r.publish_latency, tsc_ghz_);
            q_waits[i]  = tsc_to_ns(r.queue_wait,      tsc_ghz_);
            matches[i]  = tsc_to_ns(r.match_latency,   tsc_ghz_);
            pubs[i]     = tsc_to_ns(r.publish_latency, tsc_ghz_);
        }

        auto pct = [&](std::vector<uint64_t>& v, double p) -> uint64_t {
            size_t idx = (size_t)(p * (v.size() - 1));
            std::nth_element(v.begin(), v.begin() + idx, v.end());
            return v[idx];
        };

        LatencyStats s{};
        s.p50_ns       = pct(totals, 0.50);
        s.p90_ns       = pct(totals, 0.90);
        s.p99_ns       = pct(totals, 0.99);
        s.p999_ns      = pct(totals, 0.999);
        s.max_ns       = *std::max_element(totals.begin(), totals.end());
        s.p99_queue_ns   = pct(q_waits, 0.99);
        s.p99_match_ns   = pct(matches, 0.99);
        s.p99_publish_ns = pct(pubs,    0.99);

        // Stability: compare p99 of first vs second half
        std::vector<uint64_t> h1(totals.begin(), totals.begin() + n_ / 2);
        std::vector<uint64_t> h2(totals.begin() + n_ / 2, totals.end());
        double p1 = (double)pct(h1, 0.99);
        double p2 = (double)pct(h2, 0.99);
        s.stability_ratio = (p1 > p2) ? p1 / p2 : p2 / p1;

        return s;
    }
};
