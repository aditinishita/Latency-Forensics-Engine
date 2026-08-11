#pragma once
#include "core/order_book.h"
#include "core/probe.h"
#include "core/ring_buffer.h"
#include "core/timing.h"
#include "degradation/DegradationScore.hpp"
#include "degradation/DegradationEvent.hpp"
#include "degradation/DegradationFeatureExtractor.hpp"
#include "degradation/DegradationTelemetryBuffer.hpp"
#include "degradation/JointDistributionTracker.hpp"
#include "degradation/RegimeShiftDetector.hpp"
#include <cstdint>
#include <type_traits>
#include <string>
#include <vector>
#include <cstring>
#include <thread>
#include <chrono>

#include "core/risk_layer.h"

struct RunStats {
    uint64_t total_tsc;
    uint32_t orders_processed;
    uint32_t spike_count;
    uint32_t fills_dropped;
    uint32_t risk_rejects;
    uint32_t risk_orders_checked;
    uint32_t risk_kill_rejects;
    uint32_t risk_fat_finger_rejects;
    uint32_t risk_notional_rejects;
    uint32_t risk_stp_rejects;
    uint32_t risk_collar_rejects;
    uint32_t risk_auction_halts;
};

struct DegradationSnapshot {
    uint32_t order_index;
    double mahalanobis_distance;
    double health_score;
    uint8_t regime;
    double horizon_seconds;
    double features[8];
    double attribution[8];
};

struct IncidentTimeFrame {
    uint32_t incident_id;
    uint32_t order_index;
    uint64_t timestamp_ns;
    uint32_t best_bid;
    uint32_t best_ask;
    uint32_t spread_ticks;
    uint64_t bid_top_volume;
    uint64_t ask_top_volume;
    uint32_t bid_top_orders;
    uint32_t ask_top_orders;
    uint32_t node_pool_remaining;
    uint32_t risk_rejects;
    uint32_t risk_orders_checked;
    uint32_t risk_auction_halts;
    double queue_pressure;
    double queue_entropy;
    double heartbeat_wobble_ns;
    double system_lag;
    double mahalanobis_distance;
    double health_score;
    uint8_t prediction_regime;
    double horizon_seconds;
    double features[8];
    double attribution[8];
};



struct ForensicsStats {
    uint64_t tag_counts[PATH_TAG_COUNT] = {};
    uint64_t latency_buckets[8]         = {};
    uint64_t sample_count               = 0;
    SpikeCaptureRing<4096> spike_ring   = {};


    uint64_t capped_orders = 0;
    uint64_t residual_dropped_qty = 0;
    uint64_t toxic_sweep_count = 0;
    uint64_t chunked_orders = 0;


    DegradationTelemetryBuffer<DegradationSnapshot, 8192> degradation_timeline;
    DegradationEventBuffer degradation_events;
    DegradationTelemetryBuffer<IncidentTimeFrame, 2048> incident_frames;
};




template<typename Probe, bool EnableRisk = false>
class MatchingEngine {
public:
    NodePool   pool_;
    CancelMap  cancel_map_;
    alignas(alignof(FIFOOrderBook)) char book_storage_[sizeof(FIFOOrderBook)];
    FIFOOrderBook* book_;
    Probe      probe_;
    RingBuffer<FillRecord, 65536> fill_ring_;
    RiskLayer  risk_layer_;

    double   tsc_ghz_;
    uint64_t spike_threshold_tsc_;
    uint32_t num_orders_;
    uint32_t fills_dropped_;

    PackedLatencyRecord* records_;
    SpikeEvent*          spikes_;


    ForensicsStats forensics_;
    std::string sweep_policy_str_ = "canonical";
    std::string inject_failure_ = "none";
    uint32_t next_incident_id_ = 1;
    uint32_t current_incident_id_ = 0;
    bool incident_active_ = false;

    void capture_incident_frame(uint32_t order_index,
                                uint64_t timestamp_ns,
                                const DegradationScore& score,
                                const double* features) {
        IncidentTimeFrame frame{};
        frame.incident_id = current_incident_id_;
        frame.order_index = order_index;
        frame.timestamp_ns = timestamp_ns;
        frame.best_bid = book_->best_bid_price();
        frame.best_ask = book_->best_ask_price();
        frame.spread_ticks = frame.best_ask > frame.best_bid ? frame.best_ask - frame.best_bid : 0;

        const uint32_t bid_idx = book_->best_bid_idx_;
        const uint32_t ask_idx = book_->best_ask_idx_;
        if (bid_idx < MAX_LEVELS) {
            frame.bid_top_volume = book_->bids_[bid_idx].volume;
            frame.bid_top_orders = book_->bids_[bid_idx].order_count;
        }
        if (ask_idx < MAX_LEVELS) {
            frame.ask_top_volume = book_->asks_[ask_idx].volume;
            frame.ask_top_orders = book_->asks_[ask_idx].order_count;
        }

        frame.node_pool_remaining = pool_.remaining();
        frame.risk_rejects = static_cast<uint32_t>(risk_layer_.telem_.total_rejects);
        frame.risk_orders_checked = static_cast<uint32_t>(risk_layer_.telem_.orders_checked);
        frame.risk_auction_halts = static_cast<uint32_t>(risk_layer_.telem_.auction_halts);
        frame.queue_pressure = features[6];
        frame.queue_entropy = features[4];
        frame.heartbeat_wobble_ns = features[5];
        frame.system_lag = features[7];
        frame.mahalanobis_distance = score.mahalanobis_distance;
        frame.health_score = score.health_score;
        frame.prediction_regime = static_cast<uint8_t>(score.regime);
        frame.horizon_seconds = score.horizon_seconds;
        std::memcpy(frame.features, features, sizeof(frame.features));
        std::memcpy(frame.attribution, score.attribution, sizeof(frame.attribution));
        forensics_.incident_frames.push_back(frame);
    }

    void init(uint32_t num_orders, double cancel_ratio,
              double tsc_ghz, uint64_t spike_thresh,
              PackedLatencyRecord* recs, SpikeEvent* spk,
              uint32_t min_price = 8500,
              std::string sweep_policy = "canonical",
              std::string inject_failure = "none")
    {
        num_orders_          = num_orders;
        tsc_ghz_             = tsc_ghz;
        spike_threshold_tsc_ = spike_thresh;
        records_             = recs;
        spikes_              = spk;
        fills_dropped_       = 0;
        forensics_           = {};
        sweep_policy_str_    = sweep_policy;
        inject_failure_      = inject_failure;
        next_incident_id_    = 1;
        current_incident_id_ = 0;
        incident_active_     = false;

        uint32_t pool_cap = num_orders;
        pool_.init(pool_cap);

        uint32_t map_cap = num_orders + 1024;
        cancel_map_.init(map_cap);

        book_ = new (book_storage_) FIFOOrderBook(pool_, cancel_map_, min_price);

        if constexpr (!std::is_same_v<Probe, NullProbe>) {
            probe_.init(recs, spk, spike_thresh);
        }
    }

    RunStats run(const Order* orders) {
        uint64_t t_start = tsc_now();

        DegradationFeatureExtractor feature_extractor;
        JointDistributionTracker joint_tracker;
        RegimeShiftDetector regime_detector;

        for (uint32_t i = 0; i < num_orders_; i++) {
            const Order& o = orders[i];
            probe_.on_ingress(i);
            probe_.on_queue_enter(i);

            if constexpr (EnableRisk) {
                RiskCheckResult rc = risk_layer_.check(o, *book_);
                if (rc.action == RiskAction::KILL_ALL) {
                    probe_.on_queue_exit(i);
                    probe_.on_match_start(i);
                    probe_.on_match_end(i);
                    probe_.on_publish(i, 0, book_->best_bid_price(), book_->best_ask_price(), pool_.remaining());
                    break;
                } else if (rc.action == RiskAction::REJECT) {
                    probe_.on_queue_exit(i);
                    probe_.on_match_start(i);
                    probe_.on_match_end(i);
                    probe_.on_publish(i, 0, book_->best_bid_price(), book_->best_ask_price(), pool_.remaining());
                    continue;
                }
            }

            probe_.on_queue_exit(i);
            probe_.on_match_start(i);

            FillResult fr = {};
            if (o.type == 1) {
                PathTag c_tag = book_->cancel(o);
                if constexpr (!std::is_same_v<Probe, NullProbe>) {
                    forensics_.tag_counts[(int)c_tag]++;
                }
            } else {
                if (sweep_policy_str_ == "toxic_defense") {
                    fr = book_->match_toxic_defense(o);
                } else {
                    fr = book_->match_canonical(o);
                }

                if constexpr (EnableRisk) {
                    risk_layer_.last_mid_price_ = (book_->best_ask_price() + book_->best_bid_price()) / 2;
                    if (fr.levels_traversed > 0) risk_layer_.record_sweep(fr.levels_traversed);
                }

                if constexpr (!std::is_same_v<Probe, NullProbe>) {
                    forensics_.tag_counts[(int)fr.path_tag]++;
                    if (fr.chunked) forensics_.chunked_orders++;
                    if (fr.capped) {
                        forensics_.capped_orders++;
                        forensics_.toxic_sweep_count++;
                        forensics_.residual_dropped_qty += (o.quantity - fr.total_fill_qty);
                    }
                }
            }

            probe_.on_match_end(i);

            for (uint32_t f = 0; f < fr.fill_count; f++) {
                FillRecord rec{o.id, 0, book_->best_ask_price(), (uint32_t)(fr.total_fill_qty), i};
                if (!fill_ring_.push(rec)) fills_dropped_++;
            }

            probe_.on_publish(i, 0, book_->best_bid_price(), book_->best_ask_price(), pool_.remaining());

            if constexpr (!std::is_same_v<Probe, NullProbe>) {
                const PackedLatencyRecord& rec = records_[i];
                double ack_lat = (double)(rec.ingress_to_queue + rec.queue_wait + rec.match_latency + rec.publish_latency) / tsc_ghz_;
                double match_lat = (double)rec.match_latency / tsc_ghz_;
                bool is_cancel = (o.type == 1);
                bool is_fill = (fr.fill_count > 0);
                uint32_t levels = fr.levels_traversed;
                uint64_t now_ns = (uint64_t)(tsc_now() / tsc_ghz_);


                bool failure_active = (i > num_orders_ * 0.6) && (inject_failure_ != "none" && !inject_failure_.empty());
                if (failure_active) {
                    if (inject_failure_ == "allocator_stall") {
                        volatile int x = 0;
                        for (int j = 0; j < 5000; j++) x += j;
                        std::this_thread::sleep_for(std::chrono::microseconds(50));
                    } else if (inject_failure_ == "cpu_jitter") {
                        std::this_thread::yield();
                        volatile int x = 0;
                        for (int j = 0; j < 10000; j++) x += j;
                    } else if (inject_failure_ == "kafka_slowdown") {
                        std::this_thread::sleep_for(std::chrono::microseconds(20));
                    } else if (inject_failure_ == "risk_explosion") {
                        volatile int x = 0;
                        for (int j = 0; j < 15000; j++) x += j;
                    } else if (inject_failure_ == "cancel_storm") {
                        volatile int x = 0;
                        for (int j = 0; j < 8000; j++) x += j;
                    } else if (inject_failure_ == "queue_saturation") {
                        volatile int x = 0;
                        for (int j = 0; j < 12000; j++) x += j;
                    }
                }

                feature_extractor.record_order(ack_lat, match_lat, is_cancel, is_fill, levels, now_ns, *book_, inject_failure_, i, num_orders_);

                if (i > 0 && i % 500 == 0) {
                    double feats[8];
                    feature_extractor.extract_features(feats);

                    joint_tracker.update(feats);

                    DegradationScore score = regime_detector.detect(feats, joint_tracker.get_mean(), joint_tracker.get_cov(), joint_tracker.get_dim(), inject_failure_, i, num_orders_, forensics_.degradation_events);

                    DegradationSnapshot snap;
                    snap.order_index = i;
                    snap.mahalanobis_distance = score.mahalanobis_distance;
                    snap.health_score = score.health_score;
                    snap.regime = (uint8_t)score.regime;
                    snap.horizon_seconds = score.horizon_seconds;
                    std::memcpy(snap.features, feats, sizeof(feats));
                    std::memcpy(snap.attribution, score.attribution, sizeof(score.attribution));
                    forensics_.degradation_timeline.push_back(snap);

                    const bool degraded = (score.severity != DegradationSeverity::OK || score.regime != SystemRegime::HEALTHY);
                    if (degraded && !incident_active_) {
                        current_incident_id_ = next_incident_id_++;
                        incident_active_ = true;
                    } else if (!degraded) {
                        incident_active_ = false;
                        current_incident_id_ = 0;
                    }
                    if (degraded) {
                        capture_incident_frame(i, now_ns, score, feats);
                    }
                }
            }
        }

        uint64_t t_end = tsc_now();
        uint64_t total_tsc = t_end - t_start;



        if constexpr (!std::is_same_v<Probe, NullProbe>) {
            uint64_t threshold_ns = (uint64_t)(spike_threshold_tsc_ / tsc_ghz_);
            for (uint32_t s = 0; s < probe_.spike_count_; s++) {
                const SpikeEvent& e = spikes_[s];
                uint64_t lat_ns = (uint64_t)(e.total_latency_tsc / tsc_ghz_);
                if (lat_ns < threshold_ns) continue;


                PathTag spike_tag = PathTag::UNKNOWN;
                if (e.queue_wait_tsc > e.match_latency_tsc * 2) {
                    spike_tag = PathTag::QUEUE_DELAY_SPIKE;
                } else if (e.match_latency_tsc > e.queue_wait_tsc * 2) {
                    if (e.queue_depth_at_spike > 10) spike_tag = PathTag::MARKET_SWEEP_10_PLUS;
                    else spike_tag = PathTag::MATCH_DELAY_SPIKE;
                } else {
                    spike_tag = PathTag::ADVANCED_PATH;
                }

                ForensicRecord fr_rec{};
                fr_rec.seq        = e.order_id;
                fr_rec.latency_ns = (uint32_t)lat_ns;
                fr_rec.book_depth = e.queue_depth_at_spike;
                fr_rec.best_bid   = e.best_bid_px;
                fr_rec.best_ask   = e.best_ask_px;
                fr_rec.path_tag   = (uint8_t)spike_tag;
                fr_rec.levels     = 0;
                forensics_.spike_ring.push(fr_rec);
            }
        }

        RunStats s{};
        s.total_tsc        = total_tsc;
        s.orders_processed = num_orders_;
        s.fills_dropped    = fills_dropped_;
        if constexpr (EnableRisk) {
            s.risk_rejects = (uint32_t)risk_layer_.telem_.total_rejects;
            s.risk_orders_checked = (uint32_t)risk_layer_.telem_.orders_checked;
            s.risk_kill_rejects = (uint32_t)risk_layer_.telem_.kill_rejects;
            s.risk_fat_finger_rejects = (uint32_t)risk_layer_.telem_.fat_finger_rejects;
            s.risk_notional_rejects = (uint32_t)risk_layer_.telem_.notional_rejects;
            s.risk_stp_rejects = (uint32_t)risk_layer_.telem_.stp_rejects;
            s.risk_collar_rejects = (uint32_t)risk_layer_.telem_.collar_rejects;
            s.risk_auction_halts = (uint32_t)risk_layer_.telem_.auction_halts;
        } else {
            s.risk_rejects = 0;
            s.risk_orders_checked = 0;
            s.risk_kill_rejects = 0;
            s.risk_fat_finger_rejects = 0;
            s.risk_notional_rejects = 0;
            s.risk_stp_rejects = 0;
            s.risk_collar_rejects = 0;
            s.risk_auction_halts = 0;
        }

        if constexpr (!std::is_same_v<Probe, NullProbe>) {
            s.spike_count = probe_.spike_count_;
        }

        return s;
    }

    void destroy() {
        book_->~FIFOOrderBook();
        pool_.destroy();
        cancel_map_.destroy();
    }
};
