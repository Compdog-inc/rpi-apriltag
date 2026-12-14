#pragma once

#include <array>
#include <random>

#include "Eigen/Core"
#include "math/geometry/Pose3d.h"
#include "math/geometry/Rotation2d.h"
#include "math/geometry/Rotation3d.h"
#include "math/geometry/Transform2d.h"
#include "math/geometry/Transform3d.h"
#include "math/geometry/Translation2d.h"
#include "math/geometry/Translation3d.h"

inline Transform3d convertEDNToNWU(const Transform3d &ednTransform)
{
    Translation3d ednTranslation = ednTransform.getTranslation();
    Translation3d nwuTranslation(ednTranslation.getZ(), -ednTranslation.getX(),
                                 -ednTranslation.getY());

    Eigen::Quaterniond ednQuat = ednTransform.getRotation().getQuaternion();
    Eigen::Quaterniond nwuQuat(ednQuat.w(), ednQuat.z(), -ednQuat.x(), -ednQuat.y());

    return Transform3d(nwuTranslation, Rotation3d(nwuQuat));
}

inline Pose3d convertEDNToNWU(const Pose3d &ednPose)
{
    Transform3d ednTransform(ednPose.getTranslation(), ednPose.getRotation());
    Transform3d nwuTransform = convertEDNToNWU(ednTransform);
    return Pose3d(nwuTransform.getTranslation(), nwuTransform.getRotation());
}

inline Transform3d convertNWUToEDN(const Transform3d &nwuTransform)
{
    Translation3d nwuTranslation = nwuTransform.getTranslation();
    Translation3d ednTranslation(-nwuTranslation.getY(), -nwuTranslation.getZ(),
                                 nwuTranslation.getX());

    Eigen::Quaterniond nwuQuat = nwuTransform.getRotation().getQuaternion();
    Eigen::Quaterniond ednQuat(nwuQuat.w(), -nwuQuat.y(), -nwuQuat.z(), nwuQuat.x());

    return Transform3d(ednTranslation, Rotation3d(ednQuat));
}

inline Pose3d convertNWUToEDN(const Pose3d &nwuPose)
{
    Transform3d nwuTransform(nwuPose.getTranslation(), nwuPose.getRotation());
    Transform3d ednTransform = convertNWUToEDN(nwuTransform);
    return Pose3d(ednTransform.getTranslation(), ednTransform.getRotation());
}

/**
 * @brief Calculates the area of a quadrilateral defined by four corners.
 */
inline double calculateQuadrilateralArea(const std::array<std::pair<double, double>, 4> &corners)
{
    return std::abs((corners[0].first * corners[1].second + corners[1].first * corners[2].second +
                     corners[2].first * corners[3].second + corners[3].first * corners[0].second) -
                    (corners[1].first * corners[0].second + corners[2].first * corners[1].second +
                     corners[3].first * corners[2].second + corners[0].first * corners[3].second)) /
           2.0;
}
