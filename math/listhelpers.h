//
// Created by basti on 25/05/2026.
//


#ifndef LISTHELPERSM_H
#define LISTHELPERSM_H

#include <vector>
#include <numeric>
#include <algorithm>
#include <cmath>

namespace ListHelpers {

    // sort array ascending
    // Takes by value to avoid mutating the original vector, returns sorted copy
    template <typename T>
    inline std::vector<T> asc(std::vector<T> arr) {
        std::sort(arr.begin(), arr.end());
        return arr;
    }

    template <typename T>
    inline T sum(const std::vector<T>& arr) {
        return std::accumulate(arr.begin(), arr.end(), T(0));
    }

    template <typename T>
    inline double mean(const std::vector<T>& arr) {
        if (arr.empty()) return 0.0;
        return static_cast<double>(sum(arr)) / arr.size();
    }

    // sample standard deviation
    // Note: Renamed from 'std' to 'std_dev' to avoid shadowing the C++ std namespace
    template <typename T>
    inline double std_dev(const std::vector<T>& arr) {
        if (arr.size() < 2) return 0.0;
        double mu = mean(arr);
        double sum_diff_sq = 0.0;
        for (const auto& a : arr) {
            double diff = static_cast<double>(a) - mu;
            sum_diff_sq += diff * diff;
        }
        return std::sqrt(sum_diff_sq / (arr.size() - 1));
    }

    template <typename T>
    inline double quantile(const std::vector<T>& arr, double q) {
        if (arr.empty()) return 0.0;
        std::vector<T> sorted = asc(arr);
        double pos = (sorted.size() - 1) * q;
        std::size_t base = static_cast<std::size_t>(std::floor(pos));
        double rest = pos - base;

        if (base + 1 < sorted.size()) {
            return static_cast<double>(sorted[base]) + rest * (static_cast<double>(sorted[base + 1]) - static_cast<double>(sorted[base]));
        } else {
            return static_cast<double>(sorted[base]);
        }
    }

    template <typename T>
    inline double q25(const std::vector<T>& arr) {
        return quantile(arr, 0.25);
    }

    template <typename T>
    inline double q50(const std::vector<T>& arr) {
        return quantile(arr, 0.50);
    }

    template <typename T>
    inline double q75(const std::vector<T>& arr) {
        return quantile(arr, 0.75);
    }

    template <typename T>
    inline double median(const std::vector<T>& arr) {
        return q50(arr);
    }

} // namespace ListHelpers

#endif //LISTHELPERSM_H
