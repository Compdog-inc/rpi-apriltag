#include "pipeline/PoseMath.h"

#include <cmath>
#include <numbers>

namespace pose_math
{
    Components components(const Pose3d &pose)
    {
        const auto rotation = pose.getRotation().getQuaternion().toRotationMatrix();
        return {pose.getX().value(), pose.getY().value(), pose.getZ().value(),
                std::atan2(rotation(2, 1), rotation(2, 2)),
                std::atan2(-rotation(2, 0), std::hypot(rotation(0, 0), rotation(1, 0))),
                std::atan2(rotation(1, 0), rotation(0, 0))};
    }

    Pose3d pose(const Components &values)
    {
        return Pose3d(units::length::meter_t(values[0]), units::length::meter_t(values[1]),
                      units::length::meter_t(values[2]),
                      Rotation3d(units::angle::radian_t(values[3]),
                                 units::angle::radian_t(values[4]),
                                 units::angle::radian_t(values[5])));
    }

    double angleDifference(double a, double b)
    {
        return std::abs(std::remainder(a - b, 2.0 * std::numbers::pi));
    }

    double planarDistance(const Pose3d &a, const Pose3d &b)
    {
        const auto first = components(a);
        const auto second = components(b);
        return std::hypot(first[0] - second[0], first[1] - second[1]) +
               0.45 * angleDifference(first[5], second[5]);
    }
}
