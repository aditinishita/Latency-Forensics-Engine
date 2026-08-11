#pragma once
#include <cstdint>
#include <cmath>
#include <vector>
#include "../core/order_book.h"

class QueuePressureTracker {
private:
    double last_entropy_ = 0.0;
    double current_pressure_ = 0.0;

public:
    double compute_entropy(const FIFOOrderBook& book) {
        std::vector<double> volumes;


        uint32_t bids_sampled = 0;
        for (int i = static_cast<int>(book.best_bid_idx_); i >= 0 && bids_sampled < 10; i--) {
            if (book.bids_[i].head != nullptr) {
                volumes.push_back(static_cast<double>(book.bids_[i].volume));
                bids_sampled++;
            }
        }


        uint32_t asks_sampled = 0;
        for (uint32_t i = book.best_ask_idx_; i < MAX_LEVELS && asks_sampled < 10; i++) {
            if (book.asks_[i].head != nullptr) {
                volumes.push_back(static_cast<double>(book.asks_[i].volume));
                asks_sampled++;
            }
        }

        if (volumes.empty()) return 0.0;

        double total = 0.0;
        for (double v : volumes) {
            total += v;
        }

        double entropy = 0.0;
        for (double v : volumes) {
            double p = v / total;
            if (p > 0.0) {
                entropy -= p * std::log2(p);
            }
        }
        return entropy;
    }

    void update(const FIFOOrderBook& book) {
        double entropy = compute_entropy(book);


        double diff = std::abs(entropy - last_entropy_);
        current_pressure_ = 0.95 * current_pressure_ + 0.05 * diff;
        last_entropy_ = entropy;
    }

    double get_entropy() const {
        return last_entropy_;
    }

    double get_pressure() const {
        return current_pressure_;
    }
};
