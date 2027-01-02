#pragma once

#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "apriltag/ApriltagPoseEstimator.h"
#include "pipeline/PoseKalmanFilter.h"
#include "pipeline/PoseObservationMatcher.h"

struct TrackedRobotPose {
    std::optional<EstimatedRobotPose> raw;
    std::optional<EstimatedRobotPose> filtered;
    std::string sourceCameraId;
};

struct RobotPoseMeasurement {
    PoseKalmanFilter::TimePoint captureTime;
    EstimatedRobotPose estimate;
    std::string cameraId;
    Pose3d rawPose;
};

class RobotPoseTracker {
public:
    TrackedRobotPose update(const std::string& cameraId, const CalibratedCamera& camera,
                            const CameraDetectionUpdate& update,
                            std::vector<ApriltagPoseEstimate>& tagPoses,
                            const ApriltagDetectorSettings& settings,
                            ApriltagPoseEstimator& estimator);
    using ExternalMode = PoseKalmanFilter::ExternalMode;
    void setRobotMode(ExternalMode mode);
    bool setRobotPose(PoseKalmanFilter::TimePoint timestamp, const Pose2d& pose,
                      double forwardVelocity, double leftVelocity, double angularVelocity);
    void clearRobotPose();
    void clearCamera(const std::string& cameraId);
    void reset();
    std::optional<RobotPoseMeasurement> takeMeasurement(PoseKalmanFilter::TimePoint now);

private:
    struct RobotPoseSample {
        PoseKalmanFilter::TimePoint timestamp;
        Pose2d pose;
        double angularVelocity;
    };
    std::mutex mutex;
    PoseKalmanFilter filter;
    std::optional<EstimatedRobotPose> lastEstimate;
    std::optional<PoseKalmanFilter::TimePoint> lastVisionTime;
    std::string lastCameraId;
    std::optional<PoseKalmanFilter::TimePoint> lastNoiseWarning;
    PoseObservationMatcher matcher;
    std::optional<RobotPoseSample> robotPose;
    ExternalMode externalMode = ExternalMode::InternalOnly;
    std::optional<RobotPoseMeasurement> pendingMeasurement;
};
