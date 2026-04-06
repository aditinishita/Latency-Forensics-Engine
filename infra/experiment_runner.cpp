#include "experiment_runner.h"
#include <cstdio>
#include <cstring>
#include <ctime>
#include <cassert>
#include <algorithm>
#include <numeric>

// ─────────────────────────────────────────────────────────────
// Helper: next power-of-2 >= n
// ─────────────────────────────────────────────────────────────
static uint32_t next_pow2(uint32_t n) {
    uint32_t p = 1;
    while (p < n) p <<= 1;
    return p;
}

// ─────────────────────────────────────────────────────────────
// run_single
// ─────────────────────────────────────────────────────────────
int64_t ExperimentRunner::run_single(const RunConfig& cfg) {
    // ── 1. Allocate hot-path buffers ──
    auto* orders  = new Order[cfg.num_orders];
    auto* records = new PackedLatencyRecord[cfg.num_orders];
    auto* spikes  = new SpikeEvent[100000];

    // ── 2. Generate deterministic order stream ──
    OrderGenerator gen;
    gen.init(cfg.seed, cfg.cancel_ratio, cfg.price_stddev, cfg.mid_price);
    gen.generate(orders, cfg.num_orders);

    // ── 3. Baseline run (NullProbe — zero overhead) ──
    {
        MatchingEngine<NullProbe> null_eng;
        null_eng.init(cfg.num_orders, cfg.cancel_ratio, tsc_ghz_,
                      0, nullptr, nullptr, cfg.min_price);
        RunStats base = null_eng.run(orders);
        null_eng.destroy();

        // baseline_avg_ns is used later; stash in a local
        double baseline_ns = (double)base.total_tsc / tsc_ghz_ / (double)cfg.num_orders;

        // ── 4. Instrumented run (RecordingProbe) ──
        uint64_t thresh = (uint64_t)(500.0 * tsc_ghz_);

        MatchingEngine<RecordingProbe> rec_eng;
        rec_eng.init(cfg.num_orders, cfg.cancel_ratio, tsc_ghz_,
                     thresh, records, spikes, cfg.min_price);
        RunStats rs = rec_eng.run(orders);
        rec_eng.destroy();

        // ── 5. Compute percentiles ──
        PostProcessor pp;
        pp.init(records, cfg.num_orders, tsc_ghz_);
        LatencyStats stats = pp.compute_percentiles();

        // ── 6. Classify spikes ──
        SpikeClassifier sc;
        sc.init(tsc_ghz_);
        auto* cspikes = new ClassifiedSpike[rs.spike_count + 1];
        sc.classify_all(spikes, rs.spike_count, stats, cspikes);

        // ── 7. Print terminal summary ──
        double overhead = (double)stats.p50_ns / baseline_ns - 1.0;
        uint64_t throughput = (uint64_t)(
            (double)cfg.num_orders / ((double)base.total_tsc / tsc_ghz_ / 1e9));

        printf("\n=== RUN RESULTS ===\n");
        printf("  Config     : %s\n", cfg.config_name.c_str());
        printf("  p50        : %llu ns\n",  (unsigned long long)stats.p50_ns);
        printf("  p90        : %llu ns\n",  (unsigned long long)stats.p90_ns);
        printf("  p99        : %llu ns\n",  (unsigned long long)stats.p99_ns);
        printf("  p999       : %llu ns\n",  (unsigned long long)stats.p999_ns);
        printf("  max        : %llu ns\n",  (unsigned long long)stats.max_ns);
        printf("  throughput : %llu ops/sec\n", (unsigned long long)throughput);
        printf("  spikes     : %u\n", rs.spike_count);
        printf("  overhead   : %.1f%%\n", overhead * 100.0);
        printf("  stability  : %.2f\n", stats.stability_ratio);
        if (stats.stability_ratio > 1.15)
            printf("  WARNING: run unstable (stability_ratio=%.2f > 1.15)\n",
                   stats.stability_ratio);
        if (overhead > 0.20)
            printf("  WARNING: overhead > 20%% — measurement contaminating results\n");

        // Spike class counts
        uint32_t cls_count[5] = {};
        for (uint32_t i = 0; i < rs.spike_count; i++)
            cls_count[(int)cspikes[i].cls]++;
        const char* cls_names[] = {
            "OS_INTERFERENCE","QUEUE_BACKLOG","MATCH_PATHOLOGY","ALLOCATOR_STALL","UNKNOWN"
        };
        for (int c = 0; c < 5; c++)
            if (cls_count[c] > 0)
                printf("    %s: %u\n", cls_names[c], cls_count[c]);

        // ── 8. Write to database ──
        RunRecord rr{};
        rr.config_name  = cfg.config_name;
        rr.env_quality  = "CONTROLLED";
        rr.status       = "complete";
        rr.tsc_ghz      = tsc_ghz_;
        rr.stability    = stats.stability_ratio;
        rr.num_orders   = cfg.num_orders;
        rr.seed         = cfg.seed;
        rr.cancel_ratio = cfg.cancel_ratio;
        rr.price_stddev = cfg.price_stddev;
        rr.fill_sha256  = "";   // binary log not wired in minimal; extend later
        rr.created_at   = (uint64_t)time(nullptr);

        int64_t run_id = db_.insert_run(rr);

        MetricRecord mr{};
        mr.run_id       = run_id;
        mr.throughput   = throughput;
        mr.p50_ns       = stats.p50_ns;
        mr.p90_ns       = stats.p90_ns;
        mr.p99_ns       = stats.p99_ns;
        mr.p999_ns      = stats.p999_ns;
        mr.max_ns       = stats.max_ns;
        mr.baseline_avg = (uint64_t)baseline_ns;
        mr.overhead_pct = overhead;
        mr.q_p99_ns     = stats.p99_queue_ns;
        mr.m_p99_ns     = stats.p99_match_ns;
        mr.pub_p99_ns   = stats.p99_publish_ns;
        db_.insert_metrics(mr);

        // Insert spike records
        for (uint32_t i = 0; i < rs.spike_count; i++) {
            const SpikeEvent& e = cspikes[i].event;
            SpikeRecord sr{};
            sr.run_id        = run_id;
            sr.order_id      = e.order_id;
            sr.total_ns      = (uint64_t)(e.total_latency_tsc / tsc_ghz_);
            sr.queue_wait_ns = (uint64_t)(e.queue_wait_tsc    / tsc_ghz_);
            sr.match_ns      = (uint64_t)(e.match_latency_tsc / tsc_ghz_);
            sr.spike_class   = cls_names[(int)cspikes[i].cls];
            sr.queue_depth   = e.queue_depth_at_spike;
            sr.best_bid      = e.best_bid_px;
            sr.best_ask      = e.best_ask_px;
            sr.pool_remain   = e.node_pool_remaining;
            db_.insert_spike(sr);
        }

        // ── 9. Cleanup ──
        delete[] cspikes;
        delete[] orders;
        delete[] records;
        delete[] spikes;

        printf("Run complete. run_id = %lld\n", (long long)run_id);
        printf("Results in latency.db\n");
        return run_id;
    }
}

// ─────────────────────────────────────────────────────────────
// run_ab
// ─────────────────────────────────────────────────────────────
ExperimentResult ExperimentRunner::run_ab(const RunConfig& a, const RunConfig& b) {
    printf("\n=== A/B EXPERIMENT ===\n");
    printf("Config A: %s\n", a.config_name.c_str());
    printf("Config B: %s\n", b.config_name.c_str());

    // 2 warmup runs (discarded)
    printf("Warmup runs (discarded)...\n");
    run_single(a);
    run_single(a);

    // 7 measurement runs interleaved: A B A B A B A
    static const bool is_a[7] = {true, false, true, false, true, false, true};
    std::vector<int64_t>  all_run_ids;
    std::vector<uint64_t> a_p99s, b_p99s;

    for (int i = 0; i < 7; i++) {
        const RunConfig& cfg = is_a[i] ? a : b;
        printf("Measurement run %d/%d (%s)...\n", i+1, 7, cfg.config_name.c_str());
        int64_t rid = run_single(cfg);
        all_run_ids.push_back(rid);

        MetricRecord m = db_.get_metrics(rid);
        if (is_a[i]) a_p99s.push_back(m.p99_ns);
        else          b_p99s.push_back(m.p99_ns);
    }

    // Compute statistics
    double snr    = MetricsAggregator::compute_snr(a_p99s, b_p99s);
    double welch  = MetricsAggregator::welch_p_value(a_p99s, b_p99s);
    bool   sig    = MetricsAggregator::is_significant(snr, welch);
    double med_a  = (double)MetricsAggregator::median(a_p99s);
    double med_b  = (double)MetricsAggregator::median(b_p99s);
    double psd    = MetricsAggregator::pooled_stddev(a_p99s, b_p99s);

    printf("\n=== A/B RESULTS ===\n");
    printf("  Median p99 A: %.0f ns\n", med_a);
    printf("  Median p99 B: %.0f ns\n", med_b);
    printf("  Delta p99   : %.0f ns\n", med_b - med_a);
    printf("  SNR         : %.2f\n", snr);
    printf("  Welch p     : %.4f\n", welch);
    printf("  Verdict     : %s\n", sig ? "SIGNIFICANT" : "INCONCLUSIVE");

    ExperimentResult result{};
    result.run_ids       = all_run_ids;
    result.median_p99_ns = med_a;
    result.stddev_p99_ns = psd;
    result.snr           = snr;
    result.welch_p       = welch;
    result.significant   = sig;
    return result;
}
