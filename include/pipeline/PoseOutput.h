#pragma once

#include "math/geometry/Pose3d.h"

#include <cmath>

inline Pose3d robotPoseForOutput(const Pose3d &pose, bool snapToFloor)
{
    if (!snapToFloor)
        return pose;

    const auto rotation = pose.getRotation().getQuaternion().toRotationMatrix();
    const units::angle::radian_t yaw{std::atan2(rotation(1, 0), rotation(0, 0))};
    return Pose3d(pose.getX(), pose.getY(), units::length::meter_t{0},
                  Rotation3d(units::angle::radian_t{0}, units::angle::radian_t{0}, yaw));
}
