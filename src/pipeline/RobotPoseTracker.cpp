#include "pipeline/RobotPoseTracker.h"
#include "pipeline/PoseMath.h"
#include "pipeline/PoseMeasurementNoise.h"
#include "logger.h"

#include <utility>

namespace
{
    std::optional<EstimatedRobotPose> solve(
        ApriltagPoseEstimator &estimator, const CalibratedCamera &camera,
        const CameraDetectionUpdate &update, const std::vector<ApriltagPoseEstimate> &tagPoses,
        const ApriltagDetectorSettings &settings, const Pose2d &seed)
    {
        if (!settings.alwaysUseSingleTagPoseEstimation && tagPoses.size() >= 2)
            if (auto estimate = estimator.estimatePnp(camera, update, tagPoses))
                return estimate;
        if (settings.singleTagPoseAlgorithm == "lowestAmbiguity")
            return estimator.estimateLowestAmbiguity(camera, update, tagPoses);
        if (settings.singleTagPoseAlgorithm == "closestToFloor")
            return estimator.estimateClosestToFloor(camera, update, tagPoses);
        if (settings.singleTagPoseAlgorithm == "closestToPose")
            return estimator.estimateClosestToPose(camera, update, tagPoses, seed);
        if (settings.singleTagPoseAlgorithm == "averagePose")
            return estimator.estimateAveragePose(camera, update, tagPoses);
        if (settings.singleTagPoseAlgorithm == "distanceTrigSolve")
        {
            estimator.updateRobotOrientation(update.timestamp, seed.getRotation());
            return estimator.estimateDistanceTrigSolve(camera, update, tagPoses);
        }
        return std::nullopt;
    }
}

TrackedRobotPose RobotPoseTracker::update(
    const std::string &cameraId, const CalibratedCamera &camera,
    const CameraDetectionUpdate &update, std::vector<ApriltagPoseEstimate> &tagPoses,
    const ApriltagDetectorSettings &settings, ApriltagPoseEstimator &estimator)
{
    std::lock_guard lock(mutex);
    const auto timestamp = update.captureTime;
    TrackedRobotPose result;
    const auto filteredAt = [&](PoseKalmanFilter::TimePoint time) -> std::optional<EstimatedRobotPose>
    {
        const auto last = filter.lastMeasurementTime();
        if (!last || !lastEstimate || time - *last > std::chrono::seconds(1))
            return std::nullopt;
        const auto pose = filter.poseAt(time);
        if (!pose)
            return std::nullopt;
        result.sourceCameraId = lastCameraId;
        auto current = *lastEstimate;
        current.pose = *pose;
        return current;
    };

    auto seed = filter.poseAt(timestamp);
    if (!seed && filter.lastMeasurementTime())
    {
        result.filtered = filteredAt(*filter.lastMeasurementTime());
        return result;
    }
    auto match = matcher.match(cameraId, camera, update, tagPoses,
                               estimator.getFieldLayout(), seed);
    if (!match.seed)
    {
        result.filtered = filteredAt(timestamp);
        return result;
    }
    const auto values = pose_math::components(*match.seed);
    const Pose2d seed2d(match.seed->getX(), match.seed->getY(),
                        units::angle::radian_t(values[5]));
    result.raw = solve(estimator, camera, update, match.tags, settings, seed2d);
    const auto noise = result.raw
        ? estimatePoseMeasurementNoise(*result.raw, camera, estimator.getFieldLayout(), match.tags)
        : std::nullopt;
    if (result.raw && !noise)
    {
        if (!lastNoiseWarning || timestamp - *lastNoiseWarning >= std::chrono::seconds(5))
        {
            if (const auto logger = Logger::get("RobotPoseTracker"))
                logger->warn("Cannot estimate pose uncertainty from tag corner geometry; measurement rejected");
            lastNoiseWarning = timestamp;
        }
    }
    if (result.raw && noise && filter.update(timestamp, result.raw->pose, *noise))
    {
        const auto last = filter.lastMeasurementTime();
        if (last && *last == timestamp)
        {
            lastEstimate = result.raw;
            lastCameraId = cameraId;
        }
        matcher.commit(std::move(match));
    }
    const auto last = filter.lastMeasurementTime();
    result.filtered = filteredAt(last && *last > timestamp ? *last : timestamp);
    return result;
}
