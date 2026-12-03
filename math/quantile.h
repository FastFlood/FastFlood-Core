#ifndef QUANTILE_H
#define QUANTILE_H

#include <vector>
#include <algorithm>
#include <stdexcept>

/**
 * Compute the q‐th quantile of a list of doubles using linear interpolation.
 *
 * @param list  A non‐empty vector of double values.
 * @param q     Quantile between 0 and 1 (inclusive). Values outside [0,1] will be clamped.
 * @return      The interpolated quantile value. If q ≤ 0 returns the minimum; if q ≥ 1 returns the maximum.
 * @throws      std::invalid_argument if the input list is empty.
 */
inline double GetQuantileValue(const std::vector<double>& list, double q)
{
    if (list.empty()) {
        throw std::invalid_argument("Cannot compute quantile of an empty list.");
    }

    // Clamp q to [0,1]
    if (q <= 0.0) return *std::min_element(list.begin(), list.end());
    if (q >= 1.0) return *std::max_element(list.begin(), list.end());

    // Copy and sort the list
    std::vector<double> sorted = list;
    std::sort(sorted.begin(), sorted.end());

    // Number of elements
    const std::size_t n = sorted.size();

    // Compute the (floating) rank: index = q * (n - 1)
    double index = q * (n - 1);

    // Lower and upper indices
    std::size_t lower = static_cast<std::size_t>(std::floor(index));
    std::size_t upper = static_cast<std::size_t>(std::ceil(index));

    if (lower == upper) {
        // Exact index, no interpolation needed
        return sorted[lower];
    } else {
        // Linear interpolation between sorted[lower] and sorted[upper]
        double weight = index - lower;
        return sorted[lower] * (1.0 - weight) + sorted[upper] * weight;
    }
}

#endif
