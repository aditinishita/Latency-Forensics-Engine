#pragma once
#include "EWMACovariance.hpp"
#include <vector>

class JointDistributionTracker {
private:
    EWMACovariance covariance_tracker_;

public:
    JointDistributionTracker(int dim = 8, double lambda = 0.995)
        : covariance_tracker_(dim, lambda) {
        seed_baseline();
    }

    void reset() {
        covariance_tracker_.reset();
        seed_baseline();
    }

    void seed_baseline() {

        covariance_tracker_.mean_[0] = 250.0;
        covariance_tracker_.mean_[1] = 10000.0;
        covariance_tracker_.mean_[2] = 80.0;
        covariance_tracker_.mean_[3] = 0.5;
        covariance_tracker_.mean_[4] = 2.0;
        covariance_tracker_.mean_[5] = 20000.0;
        covariance_tracker_.mean_[6] = 0.05;
        covariance_tracker_.mean_[7] = 10.0;


        covariance_tracker_.cov_[0 * 8 + 0] = 225.0;
        covariance_tracker_.cov_[1 * 8 + 1] = 500.0;
        covariance_tracker_.cov_[2 * 8 + 2] = 100.0;
        covariance_tracker_.cov_[3 * 8 + 3] = 0.01;
        covariance_tracker_.cov_[4 * 8 + 4] = 0.04;
        covariance_tracker_.cov_[5 * 8 + 5] = 25000000.0;
        covariance_tracker_.cov_[6 * 8 + 6] = 0.0001;
        covariance_tracker_.cov_[7 * 8 + 7] = 4.0;

        covariance_tracker_.initialized_ = true;
    }

    void update(const double* x) {
        covariance_tracker_.update(x);
    }

    const std::vector<double>& get_mean() const {
        return covariance_tracker_.mean_;
    }

    const std::vector<double>& get_cov() const {
        return covariance_tracker_.cov_;
    }

    int get_dim() const {
        return covariance_tracker_.dim_;
    }
};
