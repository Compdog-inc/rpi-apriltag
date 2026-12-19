#include "apriltag/ApriltagPoseEstimate.h"

#include <algorithm>

ApriltagPoseEstimate::ApriltagPoseEstimate(uint8_t id, const Transform3d &pose1, double error1,
                                           const Transform3d &pose2, double error2,
                                           size_t cameraObjectIndex)
    : id(id), discriminator(0), cameraObjectIndex(cameraObjectIndex)
{
    if (error2 < 0.0)
    {
        poseBest = pose1;
        errorBest = error1;
        poseAlt = pose2;
        errorAlt = -1.0;
    }

    else if (error1 <= error2)
    {
        poseBest = pose1;
        errorBest = error1;
        poseAlt = pose2;
        errorAlt = error2;
    }
    else
    {
        poseBest = pose2;
        errorBest = error2;
        poseAlt = pose1;
        errorAlt = error1;
    }
}

double ApriltagPoseEstimate::getAmbiguity() const
{
    if (errorAlt < 0.0)
    {
        return 0.0;
    }

    return std::max(errorBest, 0.0) / std::max(errorAlt, 1e-9);
}