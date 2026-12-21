#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "apriltag/ApriltagPoseEstimator.h"

class PoseObservationMatcher
{
    struct Association
    {
        uint8_t id;
        uint8_t discriminator;
        double x;
        double y;
        Pose3d pose;
        Transform3d tagPose;
        std::chrono::steady_clock::time_point timestamp;
    };

public:
    struct Match
    {
        std::optional<Pose3d> seed;
        std::vector<ApriltagPoseEstimate> tags;

    private:
        friend class PoseObservationMatcher;
        std::string cameraId;
        std::vector<Association> associations;
        bool replaceAssociations = false;
    };

    Match match(const std::string &cameraId, const CalibratedCamera &camera,
                const CameraDetectionUpdate &update,
                std::vector<ApriltagPoseEstimate> &tagPoses,
                const ApriltagFieldLayout &layout, std::optional<Pose3d> seed);
    void commit(Match &&match);

private:
    std::unordered_map<std::string, std::vector<Association>> associations;
};
