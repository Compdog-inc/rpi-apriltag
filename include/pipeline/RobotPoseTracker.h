#pragma once

#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "apriltag/ApriltagPoseEstimator.h"
#include "pipeline/PoseKalmanFilter.h"
#include "pipeline/PoseObservationMatcher.h"

struct TrackedRobotPose
{
    std::optional<EstimatedRobotPose> raw;
    std::optional<EstimatedRobotPose> filtered;
    std::string sourceCameraId;
};

class RobotPoseTracker
{
public:
    TrackedRobotPose update(const std::string &cameraId, const CalibratedCamera &camera,
                            const CameraDetectionUpdate &update,
                            std::vector<ApriltagPoseEstimate> &tagPoses,
                            const ApriltagDetectorSettings &settings,
                            ApriltagPoseEstimator &estimator);

private:
    std::mutex mutex;
    PoseKalmanFilter filter;
    std::optional<EstimatedRobotPose> lastEstimate;
    std::string lastCameraId;
    std::optional<PoseKalmanFilter::TimePoint> lastNoiseWarning;
    PoseObservationMatcher matcher;
};
