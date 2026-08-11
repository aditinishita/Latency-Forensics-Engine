#include "experiment_runner.h"
#include "itch_order_replay.h"
#include "../engine/degradation/DegradationScore.hpp"
#include <cstdio>
#include <cstring>
#include <ctime>
#include <cassert>
#include <thread>
#include <chrono>
#include <algorithm>
#include <numeric>
#include <memory>

static const char* spike_class_name(SpikeClass cls) {
    switch (cls) {
        case SpikeClass::OS_INTERFERENCE: return "OS_INTERFERENCE";
        case SpikeClass::QUEUE_BACKLOG:   return "QUEUE_BACKLOG";
        case SpikeClass::MATCH_PATHOLOGY: return "MATCH_PATHOLOGY";
        case SpikeClass::ALLOCATOR_STALL: return "ALLOCATOR_STALL";
        case SpikeClass::UNKNOWN:
        default:                          return "UNKNOWN";
    }
}

static uint32_t next_pow2(uint32_t n) {
    uint32_t p = 1;
    while (p < n) p <<= 1;
    return p;
}




int64_t ExperimentRunner::run_single(const RunConfig& cfg) {
    auto* orders  = new Order[cfg.num_orders];
    auto* records = new PackedLatencyRecord[cfg.num_orders];
    auto* spikes  = new SpikeEvent[100000];


    memset(orders,  0, sizeof(Order) * cfg.num_orders);
    memset(records, 0, sizeof(PackedLatencyRecord) * cfg.num_orders);
    memset(spikes,  0, sizeof(SpikeEvent) * 100000);

    uint32_t effective_num_orders = cfg.num_orders;
    if (!cfg.input_itch.empty()) {
        ItchReplayStats replay_stats{};
        if (!load_itch_orders(cfg.input_itch, cfg.itch_symbol, orders, cfg.num_orders, cfg.min_price, &replay_stats)) {
            fprintf(stderr, "ERROR: Could not load ITCH replay orders from '%s'\n", cfg.input_itch.c_str());
            delete[] orders;
            delete[] records;
            delete[] spikes;
            return 0;
        }
        effective_num_orders = replay_stats.orders_written;
        printf("ITCH replay: %s | symbol=%s | orders=%u | messages=%llu | adds=%llu | cancels=%llu | executions=%llu | replaces=%llu | skipped=%llu\n",
               cfg.input_itch.c_str(),
               replay_stats.selected_symbol[0] ? replay_stats.selected_symbol : (cfg.itch_symbol.empty() ? "UNKNOWN" : cfg.itch_symbol.c_str()),
               replay_stats.orders_written,
               (unsigned long long)replay_stats.messages_read,
               (unsigned long long)replay_stats.add_messages,
               (unsigned long long)replay_stats.cancel_messages,
               (unsigned long long)replay_stats.execution_messages,
               (unsigned long long)replay_stats.replace_messages,
               (unsigned long long)replay_stats.skipped_messages);
    } else {
        OrderGenerator gen;
        gen.init(cfg.seed, cfg.cancel_ratio, cfg.price_stddev, cfg.mid_price,
                 cfg.regime.c_str());
        gen.generate(orders, cfg.num_orders);


        printf("Regime mode: %s\n", cfg.regime.c_str());
        gen.print_regime_stats(cfg.num_orders);
    }


    if (cfg.warmups > 0) {
        printf("\nRunning %u warmup runs (discarded)...\n", cfg.warmups);
        for (uint32_t w = 0; w < cfg.warmups; w++) {
            auto null_eng = std::make_unique<MatchingEngine<NullProbe>>();
            null_eng->init(effective_num_orders, cfg.cancel_ratio, tsc_ghz_,
                          0, nullptr, nullptr, cfg.min_price, cfg.sweep_policy);
            null_eng->run(orders);
            null_eng->destroy();
        }
        printf("Cooldown pause... ");
        fflush(stdout);
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        printf("done.\n\n");
    }

    std::vector<uint64_t> p99_arr, tpt_arr, p50_arr, max_arr;
    int64_t last_run_id = 0;
    ForensicsStats last_fstats{};

    for (uint32_t r = 0; r < cfg.runs; r++) {

        auto null_eng = std::make_unique<MatchingEngine<NullProbe>>();
        null_eng->init(effective_num_orders, cfg.cancel_ratio, tsc_ghz_,
                      0, nullptr, nullptr, cfg.min_price, cfg.sweep_policy);
        RunStats base = null_eng->run(orders);
        null_eng->destroy();
        double baseline_ns = (double)base.total_tsc / tsc_ghz_ / (double)effective_num_orders;


        uint64_t thresh = (uint64_t)(10000.0 * tsc_ghz_);
        RunStats rs;
        if (cfg.risk_enabled) {
            auto rec_eng = std::make_unique<MatchingEngine<RecordingProbe, true>>();
            rec_eng->init(effective_num_orders, cfg.cancel_ratio, tsc_ghz_,
                         thresh, records, spikes, cfg.min_price, cfg.sweep_policy, cfg.inject_failure);

            RiskConfig rcfg;
            rcfg.enabled = true;
            rcfg.max_order_size = cfg.max_order_size;
            rcfg.fat_finger_pct = cfg.fat_finger_pct;
            rcfg.max_notional = cfg.max_notional;
            rcfg.stp_enabled = cfg.stp_enabled;
            rcfg.collar_ticks = cfg.collar_ticks;
            rcfg.auction_window = cfg.auction_window;
            rcfg.auction_lvl_thresh = cfg.auction_lvl_thresh;
            rec_eng->risk_layer_.init(rcfg);

            rs = rec_eng->run(orders);
            last_fstats = rec_eng->forensics_;
            rec_eng->destroy();
        } else {
            auto rec_eng = std::make_unique<MatchingEngine<RecordingProbe, false>>();
            rec_eng->init(effective_num_orders, cfg.cancel_ratio, tsc_ghz_,
                         thresh, records, spikes, cfg.min_price, cfg.sweep_policy, cfg.inject_failure);
            rs = rec_eng->run(orders);
            last_fstats = rec_eng->forensics_;
            rec_eng->destroy();
        }


        PostProcessor pp;
        pp.init(records, effective_num_orders, tsc_ghz_);
        LatencyStats stats = pp.compute_percentiles();


        SpikeClassifier sc;
        sc.init(tsc_ghz_);
        auto* cspikes = new ClassifiedSpike[rs.spike_count + 1];
        sc.classify_all(spikes, rs.spike_count, stats, cspikes);

        double overhead = (double)stats.p50_ns / baseline_ns - 1.0;
        uint64_t throughput = (uint64_t)(
            (double)effective_num_orders / ((double)base.total_tsc / tsc_ghz_ / 1e9));

        p50_arr.push_back(stats.p50_ns);
        p99_arr.push_back(stats.p99_ns);
        max_arr.push_back(stats.max_ns);
        tpt_arr.push_back(throughput);

        printf("Run %u/%u | p50: %llu ns | p99: %llu ns | max: %llu ns | Tpt: %llu | Spikes: %u\n",
            r+1, cfg.runs,
            (unsigned long long)stats.p50_ns, (unsigned long long)stats.p99_ns,
            (unsigned long long)stats.max_ns,  (unsigned long long)throughput,
            rs.spike_count);


        RunRecord rr{};
        rr.config_name  = cfg.config_name;
        rr.env_quality  = cfg.env_quality;
        rr.status       = "complete";
        rr.tsc_ghz      = tsc_ghz_;
        rr.stability    = stats.stability_ratio;
        rr.num_orders   = effective_num_orders;
        rr.seed         = cfg.seed;
        rr.cancel_ratio = cfg.cancel_ratio;
        rr.price_stddev = cfg.price_stddev;
        rr.fill_sha256  = "";
        rr.created_at   = (uint64_t)time(nullptr);
        rr.regime       = cfg.regime;
        rr.mode         = cfg.mode;
        rr.inject_failure = cfg.inject_failure;
        rr.sweep_policy = cfg.sweep_policy;
        rr.risk_rejects = rs.risk_rejects;
        rr.risk_orders_checked = rs.risk_orders_checked;
        rr.risk_kill_rejects = rs.risk_kill_rejects;
        rr.risk_fat_finger_rejects = rs.risk_fat_finger_rejects;
        rr.risk_notional_rejects = rs.risk_notional_rejects;
        rr.risk_stp_rejects = rs.risk_stp_rejects;
        rr.risk_collar_rejects = rs.risk_collar_rejects;
        rr.risk_auction_halts = rs.risk_auction_halts;
        rr.regime_transitions = 0;
        int64_t run_id = db_.insert_run(rr);
        if (run_id <= 0) {
            fprintf(stderr, "[DB] Run record was not persisted; skipping dependent evidence rows.\n");
            delete[] cspikes;
            continue;
        }
        last_run_id = run_id;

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


        for (uint32_t i = 0; i < rs.spike_count; i++) {
            const ClassifiedSpike& cs = cspikes[i];
            SpikeRecord sr{};
            sr.run_id        = run_id;
            sr.order_id      = cs.event.order_id;
            sr.total_ns      = (uint64_t)(cs.event.total_latency_tsc / tsc_ghz_);
            sr.queue_wait_ns = (uint64_t)(cs.event.queue_wait_tsc / tsc_ghz_);
            sr.match_ns      = (uint64_t)(cs.event.match_latency_tsc / tsc_ghz_);
            sr.spike_class   = spike_class_name(cs.cls);
            sr.queue_depth   = cs.event.queue_depth_at_spike;
            sr.best_bid      = cs.event.best_bid_px;
            sr.best_ask      = cs.event.best_ask_px;
            sr.pool_remain   = cs.event.node_pool_remaining;
            db_.insert_spike(sr);
        }


        for (const auto& snap : last_fstats.degradation_timeline) {
            db_.insert_degradation_snapshot(run_id, snap.order_index, snap.mahalanobis_distance,
                snap.health_score, snap.regime, snap.horizon_seconds, snap.features, snap.attribution);
        }


        for (const auto& ev : last_fstats.degradation_events) {
            db_.insert_degradation_event(run_id, ev.order_index, ev.timestamp_ns,
                (uint8_t)ev.old_regime, (uint8_t)ev.new_regime,
                ev.mahalanobis_distance, ev.health_score, ev.description);
        }

        for (const auto& frame : last_fstats.incident_frames) {
            IncidentFrameRecord rec{};
            rec.run_id = run_id;
            rec.incident_id = frame.incident_id;
            rec.order_index = frame.order_index;
            rec.timestamp_ns = frame.timestamp_ns;
            rec.best_bid = frame.best_bid;
            rec.best_ask = frame.best_ask;
            rec.spread_ticks = frame.spread_ticks;
            rec.bid_top_volume = frame.bid_top_volume;
            rec.ask_top_volume = frame.ask_top_volume;
            rec.bid_top_orders = frame.bid_top_orders;
            rec.ask_top_orders = frame.ask_top_orders;
            rec.node_pool_remaining = frame.node_pool_remaining;
            rec.risk_rejects = frame.risk_rejects;
            rec.risk_orders_checked = frame.risk_orders_checked;
            rec.risk_auction_halts = frame.risk_auction_halts;
            rec.queue_pressure = frame.queue_pressure;
            rec.queue_entropy = frame.queue_entropy;
            rec.heartbeat_wobble_ns = frame.heartbeat_wobble_ns;
            rec.system_lag = frame.system_lag;
            rec.mahalanobis_distance = frame.mahalanobis_distance;
            rec.health_score = frame.health_score;
            rec.prediction_regime = frame.prediction_regime;
            rec.horizon_seconds = frame.horizon_seconds;
            std::memcpy(rec.features, frame.features, sizeof(rec.features));
            std::memcpy(rec.attribution, frame.attribution, sizeof(rec.attribution));
            db_.insert_incident_frame(rec);
        }

        delete[] cspikes;
    }


    double sum_p99 = 0, sum_tpt = 0;
    for (auto x : p99_arr) sum_p99 += (double)x;
    for (auto x : tpt_arr) sum_tpt += (double)x;
    double mean_p99 = p99_arr.empty() ? 0.0 : sum_p99 / p99_arr.size();
    double mean_tpt = tpt_arr.empty() ? 0.0 : sum_tpt / tpt_arr.size();

    double var_p99 = 0, var_tpt = 0;
    for (auto x : p99_arr) { double d = (double)x - mean_p99; var_p99 += d*d; }
    for (auto x : tpt_arr) { double d = (double)x - mean_tpt; var_tpt += d*d; }
    if (p99_arr.size() > 1) { var_p99 /= (p99_arr.size()-1); var_tpt /= (tpt_arr.size()-1); }
    double stddev_p99 = sqrt(var_p99);
    double stddev_tpt = sqrt(var_tpt);
    uint64_t best_p99  = *std::min_element(p99_arr.begin(), p99_arr.end());
    uint64_t worst_p99 = *std::max_element(p99_arr.begin(), p99_arr.end());
    uint64_t best_tpt  = *std::max_element(tpt_arr.begin(), tpt_arr.end());
    uint64_t worst_tpt = *std::min_element(tpt_arr.begin(), tpt_arr.end());

    printf("\n=== HARNESS AGGREGATE (%u runs) ===\n", cfg.runs);
    if (cfg.runs < 5) {
        printf("Statistics unavailable: need >=5 measured runs for stddev/best/worst claims.\n");
        printf("Last-run p99: %.0f ns | Last-run throughput: %.0f op/s\n\n", mean_p99, mean_tpt);
    } else {
        printf("%-12s | %-14s | %-14s | %-14s | %s\n",
            "Metric", "Mean", "StdDev", "Best", "Worst");
        printf("-------------|----------------|----------------|----------------|----------------\n");
        printf("%-12s | %10.0f ns   | %10.0f ns   | %10llu ns   | %10llu ns\n",
            "p99", mean_p99, stddev_p99,
            (unsigned long long)best_p99, (unsigned long long)worst_p99);
        printf("%-12s | %10.0f op   | %10.0f op   | %10llu op   | %10llu op\n\n",
            "Throughput", mean_tpt, stddev_tpt,
            (unsigned long long)best_tpt, (unsigned long long)worst_tpt);
    }


    {
        const ForensicsStats& fs = last_fstats;
        uint64_t total_tagged = 0;
        for (int t = 0; t < PATH_TAG_COUNT; t++) total_tagged += fs.tag_counts[t];

        printf("=== PATH REPORT (last run) ===\n");
        printf("%-22s %10s  %6s\n", "Path", "Count", "%");
        printf("%-22s %10s  %6s\n", "----------------------", "----------", "------");
        for (int t = 0; t < PATH_TAG_COUNT; t++) {
            if (fs.tag_counts[t] == 0) continue;
            double pct = total_tagged > 0
                ? 100.0 * fs.tag_counts[t] / total_tagged : 0.0;
            printf("%-22s %10llu  %5.1f%%\n",
                path_tag_name((PathTag)t),
                (unsigned long long)fs.tag_counts[t], pct);
        }


        const SpikeCaptureRing<4096>& ring = fs.spike_ring;
        printf("\n=== SPIKE REPORT (threshold: 10us) ===\n");
        printf("Captured spikes: %u\n", ring.size());

        uint64_t spike_tag_counts[PATH_TAG_COUNT] = {};
        uint64_t worst_ns = 0;
        uint32_t worst_tag = 0;
        for (uint32_t s = 0; s < ring.size(); s++) {
            const ForensicRecord& fr = ring.at(s);
            if (fr.path_tag < PATH_TAG_COUNT) spike_tag_counts[fr.path_tag]++;
            if (fr.latency_ns > worst_ns) {
                worst_ns  = fr.latency_ns;
                worst_tag = fr.path_tag;
            }
        }
        if (ring.size() > 0) {
            printf("Worst spike   : %llu ns  (%s)\n",
                (unsigned long long)worst_ns,
                path_tag_name((PathTag)worst_tag));
            printf("Spike paths:\n");
            for (int t = 0; t < PATH_TAG_COUNT; t++) {
                if (spike_tag_counts[t] == 0) continue;
                double pct = 100.0 * spike_tag_counts[t] / ring.size();
                printf("  %-22s  %5llu  (%4.1f%%)\n",
                    path_tag_name((PathTag)t),
                    (unsigned long long)spike_tag_counts[t], pct);
            }
        }


        printf("\n=== FULL LATENCY HISTOGRAM (%u orders) ===\n", effective_num_orders);
        uint64_t hb[8] = {};
        for (uint32_t i = 0; i < effective_num_orders; i++) {
            uint64_t tot = (uint64_t)records[i].ingress_to_queue
                         + records[i].queue_wait
                         + records[i].match_latency
                         + records[i].publish_latency;
            uint64_t ns = (uint64_t)(tot / tsc_ghz_);
            if      (ns < 100)   hb[0]++;
            else if (ns < 250)   hb[1]++;
            else if (ns < 500)   hb[2]++;
            else if (ns < 1000)  hb[3]++;
            else if (ns < 5000)  hb[4]++;
            else if (ns < 10000) hb[5]++;
            else if (ns < 50000) hb[6]++;
            else                 hb[7]++;
        }
        const char* bnames2[8] = {
            "0-100ns  ","100-250ns","250-500ns",
            "500-1us  ","1-5us    ","5-10us   ",
            "10-50us  ","50us+    "
        };
        for (int b = 0; b < 8; b++)
            printf("  %s : %7llu  (%5.2f%%)\n", bnames2[b],
                (unsigned long long)hb[b],
                effective_num_orders > 0 ? 100.0*hb[b]/effective_num_orders : 0.0);


        FILE* fsum = fopen("run_summary.csv", "w");
        if (fsum) {
            fprintf(fsum, "path_tag,count,pct\n");
            for (int t = 0; t < PATH_TAG_COUNT; t++) {
                if (fs.tag_counts[t] == 0) continue;
                double pct = total_tagged > 0
                    ? 100.0 * fs.tag_counts[t] / total_tagged : 0.0;
                fprintf(fsum, "%s,%llu,%.2f\n",
                    path_tag_name((PathTag)t),
                    (unsigned long long)fs.tag_counts[t], pct);
            }
            fclose(fsum);
            printf("\nWrote run_summary.csv\n");
        }


        FILE* fspk = fopen("spikes.csv", "w");
        if (fspk) {
            fprintf(fspk, "seq,latency_ns,path_tag,levels,book_depth,best_bid,best_ask\n");
            for (uint32_t s = 0; s < ring.size(); s++) {
                const ForensicRecord& fr = ring.at(s);
                fprintf(fspk, "%llu,%u,%s,%u,%u,%u,%u\n",
                    (unsigned long long)fr.seq,
                    fr.latency_ns,
                    path_tag_name((PathTag)fr.path_tag),
                    (unsigned)fr.levels,
                    fr.book_depth,
                    fr.best_bid,
                    fr.best_ask);
            }
            fclose(fspk);
            printf("Wrote spikes.csv (%u entries)\n", ring.size());
        }


        const auto& timeline = fs.degradation_timeline;
        const auto& events   = fs.degradation_events;

        printf("\n=== LATENCY REGIME SHIFT PREDICTOR ===\n");
        if (timeline.empty()) {
            printf("  No degradation snapshots collected.\n");
        } else {
            const auto& last = timeline.back();
            printf("  Snapshots collected : %zu\n", timeline.size());
            if (timeline.dropped() > 0) {
                printf("  Snapshots dropped   : %u (buffer capacity: %zu)\n",
                    timeline.dropped(), timeline.capacity());
            }
            printf("  Final health score  : %.1f / 100\n", last.health_score);
            printf("  Final Mahal. D^2    : %.4f\n", last.mahalanobis_distance);
            printf("  Current regime      : %s\n", system_regime_name((SystemRegime)last.regime));
            printf("  Horizon estimate    : %.1f seconds\n", last.horizon_seconds);
        }
        if (events.dropped() > 0) {
            printf("  Regime events dropped: %u (buffer capacity: %zu)\n",
                events.dropped(), events.capacity());
        }
        if (fs.incident_frames.dropped() > 0) {
            printf("  Incident frames dropped: %u (buffer capacity: %zu)\n",
                fs.incident_frames.dropped(), fs.incident_frames.capacity());
        }
        if (!events.empty()) {
            printf("\n  Regime Transitions (%zu):\n", events.size());
            for (const auto& ev : events) {
                printf("    [order %u] %s → %s  (D^2=%.2f, health=%.0f)  \"%s\"\n",
                    ev.order_index,
                    system_regime_name(ev.old_regime),
                    system_regime_name(ev.new_regime),
                    ev.mahalanobis_distance,
                    ev.health_score,
                    ev.description);
            }
        }


        static const char* FEAT_NAMES[8] = {
            "ack_latency", "fill_variance", "cancel_skew", "sweep_depth",
            "queue_entropy", "heartbeat_wobble", "queue_pressure", "system_lag"
        };

        if (!timeline.empty()) {
            const auto& last = timeline.back();
            printf("\n  Causal Attribution (last snapshot):\n");
            for (int k = 0; k < 8; k++) {
                printf("    %-20s : %.1f%%\n", FEAT_NAMES[k], last.attribution[k] * 100.0);
            }
        }
    }

    delete[] orders;
    delete[] records;
    delete[] spikes;

    return last_run_id;
}




ExperimentResult ExperimentRunner::run_ab(const RunConfig& a, const RunConfig& b) {
    printf("\n=== A/B EXPERIMENT ===\n");
    printf("Config A: %s\n", a.config_name.c_str());
    printf("Config B: %s\n", b.config_name.c_str());

    printf("Warmup runs (discarded)...\n");
    run_single(a);
    run_single(a);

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

    double snr   = MetricsAggregator::compute_snr(a_p99s, b_p99s);
    double welch = MetricsAggregator::welch_p_value(a_p99s, b_p99s);
    bool   sig   = MetricsAggregator::is_significant(snr, welch);
    double med_a = (double)MetricsAggregator::median(a_p99s);
    double med_b = (double)MetricsAggregator::median(b_p99s);
    double psd   = MetricsAggregator::pooled_stddev(a_p99s, b_p99s);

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
