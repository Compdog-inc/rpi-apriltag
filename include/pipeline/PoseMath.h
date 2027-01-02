#pragma once

#include <array>

#include "math/geometry/Pose3d.h"

namespace pose_math {
    using Components = std::array<double, 6>;

    Components components(const Pose3d& pose);
    Pose3d pose(const Components& values);
    double angleDifference(double a, double b);
    double planarDistance(const Pose3d& a, const Pose3d& b);
}  // namespace pose_math
