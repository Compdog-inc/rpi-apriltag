#pragma once

#include "apriltag/ApriltagPoseEstimator.h"

namespace pose_matching
{
    struct Candidate
    {
        uint8_t discriminator;
        bool alternate;
        Pose3d robotPose;
        double reprojectionError;
    };

    double plausibility(const Candidate &candidate);
    std::vector<Candidate> candidatesFor(const ApriltagPoseEstimate &tag,
                                         const CalibratedCamera &camera,
                                         const ApriltagFieldLayout &layout,
                                         bool hasTemporalSeed);
    std::optional<Pose3d> initialPose(const std::vector<std::vector<Candidate>> &candidates);
}
