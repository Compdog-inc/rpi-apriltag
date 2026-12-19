#pragma once

#include <algorithm>
#include <cstddef>
#include <numbers>

inline double boundedPoseStandardDeviation(std::size_t axis, double value)
{
    const double minimum = axis < 3 ? 0.0005 : 0.05 * std::numbers::pi / 180.0;
    const double maximum = axis < 3 ? 0.02 : 3.0 * std::numbers::pi / 180.0;
    return std::clamp(value, minimum, maximum);
}
