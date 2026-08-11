#pragma once
#include <vector>
#include <cmath>
#include <algorithm>

class MahalanobisMonitor {
public:



    static bool solve_linear_system(const std::vector<double>& A, const std::vector<double>& b, std::vector<double>& y, int n) {
        std::vector<double> M = A;
        y = b;

        for (int i = 0; i < n; i++) {

            double max_val = std::abs(M[i * n + i]);
            int pivot = i;
            for (int k = i + 1; k < n; k++) {
                double val = std::abs(M[k * n + i]);
                if (val > max_val) {
                    max_val = val;
                    pivot = k;
                }
            }


            if (pivot != i) {
                for (int j = 0; j < n; j++) {
                    std::swap(M[i * n + j], M[pivot * n + j]);
                }
                std::swap(y[i], y[pivot]);
            }


            if (std::abs(M[i * n + i]) < 1e-12) {
                return false;
            }


            for (int k = i + 1; k < n; k++) {
                double factor = M[k * n + i] / M[i * n + i];
                for (int j = i; j < n; j++) {
                    M[k * n + j] -= factor * M[i * n + j];
                }
                y[k] -= factor * y[i];
            }
        }


        for (int i = n - 1; i >= 0; i--) {
            for (int j = i + 1; j < n; j++) {
                y[i] -= M[i * n + j] * y[j];
            }
            y[i] /= M[i * n + i];
        }

        return true;
    }


    static double compute_mahalanobis_sq(const std::vector<double>& x,
                                         const std::vector<double>& mean,
                                         const std::vector<double>& cov,
                                         int dim) {
        std::vector<double> y(dim, 0.0);
        return compute_mahalanobis_sq_with_y(x, mean, cov, dim, y);
    }


    static double compute_mahalanobis_sq_with_y(const std::vector<double>& x,
                                                const std::vector<double>& mean,
                                                const std::vector<double>& cov,
                                                int dim,
                                                std::vector<double>& y) {
        std::vector<double> diff(dim);
        for (int i = 0; i < dim; i++) {
            diff[i] = x[i] - mean[i];
        }


        std::vector<double> reg_cov = cov;
        for (int i = 0; i < dim; i++) {
            reg_cov[i * dim + i] += 1e-5;
        }

        y.assign(dim, 0.0);
        if (!solve_linear_system(reg_cov, diff, y, dim)) {

            double dist = 0.0;
            for (int i = 0; i < dim; i++) {
                dist += diff[i] * diff[i];
                y[i] = diff[i];
            }
            return dist;
        }

        double d_sq = 0.0;
        for (int i = 0; i < dim; i++) {
            d_sq += diff[i] * y[i];
        }
        return d_sq;
    }
};
