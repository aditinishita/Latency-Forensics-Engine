#pragma once
#include <vector>
#include <cmath>
#include <algorithm>

class EWMACovariance {
public:
    int dim_;
    double lambda_;
    std::vector<double> mean_;
    std::vector<double> cov_;
    bool initialized_;

    EWMACovariance(int dim = 8, double lambda = 0.99)
        : dim_(dim), lambda_(lambda), mean_(dim, 0.0), cov_(dim * dim, 0.0), initialized_(false) {}

    void reset() {
        std::fill(mean_.begin(), mean_.end(), 0.0);
        std::fill(cov_.begin(), cov_.end(), 0.0);
        initialized_ = false;
    }

    void update(const double* x) {
        if (!initialized_) {
            for (int i = 0; i < dim_; i++) {
                mean_[i] = x[i];
            }

            for (int i = 0; i < dim_; i++) {
                for (int j = 0; j < dim_; j++) {
                    cov_[i * dim_ + j] = (i == j) ? 1.0 : 0.0;
                }
            }
            initialized_ = true;
            return;
        }


        std::vector<double> prev_mean = mean_;
        for (int i = 0; i < dim_; i++) {
            mean_[i] = lambda_ * prev_mean[i] + (1.0 - lambda_) * x[i];
        }


        for (int i = 0; i < dim_; i++) {
            double diff_i = x[i] - mean_[i];
            for (int j = 0; j < dim_; j++) {
                double diff_j = x[j] - mean_[j];
                int idx = i * dim_ + j;
                cov_[idx] = lambda_ * cov_[idx] + (1.0 - lambda_) * diff_i * diff_j;
            }
        }
    }
};
