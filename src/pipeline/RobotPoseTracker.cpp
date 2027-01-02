#include "pipeline/RobotPoseTracker.h"

#include <cmath>
#include <utility>

#include "logger.h"
#include "pipeline/PoseMath.h"
#include "pipeline/PoseMeasurementNoise.h"

namespace {
    std::optional<EstimatedRobotPose> solve(ApriltagPoseEstimator& estimator,
                                            const CalibratedCamera& camera,
                                            const CameraDetectionUpdate& update,
                                            const std::vector<ApriltagPoseEstimate>& tagPoses,
                                            const ApriltagDetectorSettings& settings,
                                            const Pose2d& seed,
                                            const std::optional<Pose2d>& robotPose) {
        if (!settings.alwaysUseSingleTagPoseEstimation && tagPoses.size() >= 2)
            if (auto estimate = estimator.estimatePnp(camera, update, tagPoses)) return estimate;
        if (settings.singleTagPoseAlgorithm == SingleTagPoseAlgorithm::LOWEST_AMBIGUITY)
            return estimator.estimateLowestAmbiguity(camera, update, tagPoses);
        if (settings.singleTagPoseAlgorithm == SingleTagPoseAlgorithm::CLOSEST_TO_FLOOR)
            return estimator.estimateClosestToFloor(camera, update, tagPoses);
        if (settings.singleTagPoseAlgorithm == SingleTagPoseAlgorithm::CLOSEST_TO_POSE)
            return estimator.estimateClosestToPose(camera, update, tagPoses, seed);
        if (settings.singleTagPoseAlgorithm == SingleTagPoseAlgorithm::AVERAGE_POSE)
            return estimator.estimateAveragePose(camera, update, tagPoses);
        if (settings.singleTagPoseAlgorithm == SingleTagPoseAlgorithm::DISTANCE_TRIG_SOLVE) {
            if (robotPose) {
                estimator.updateRobotOrientation(update.timestamp, robotPose->getRotation());
                if (auto estimate = estimator.estimateDistanceTrigSolve(camera, update, tagPoses))
                    return estimate;
            }
            return estimator.estimateLowestAmbiguity(camera, update, tagPoses);
        }
        return std::nullopt;
    }
}  // namespace

TrackedRobotPose RobotPoseTracker::update(const std::string& cameraId,
                                          const CalibratedCamera& camera,
                                          const CameraDetectionUpdate& update,
                                          std::vector<ApriltagPoseEstimate>& tagPoses,
                                          const ApriltagDetectorSettings& settings,
                                          ApriltagPoseEstimator& estimator) {
    std::lock_guard lock(mutex);
    const auto timestamp = update.captureTime;
    if (pendingMeasurement && pendingMeasurement->cameraId == cameraId &&
        timestamp >= pendingMeasurement->captureTime)
        pendingMeasurement.reset();
    TrackedRobotPose result;
    const auto filteredAt =
        [&](PoseKalmanFilter::TimePoint time) -> std::optional<EstimatedRobotPose> {
        if (!lastVisionTime || !lastEstimate || time - *lastVisionTime > std::chrono::seconds(1))
            return std::nullopt;
        const auto pose = filter.poseAt(time);
        if (!pose) return std::nullopt;
        result.sourceCameraId = lastCameraId;
        auto current = *lastEstimate;
        current.pose = *pose;
        return current;
    };

    std::optional<Pose2d> recentRobotPose;
    if (robotPose && timestamp >= robotPose->timestamp - std::chrono::milliseconds(50) &&
        timestamp <= robotPose->timestamp + std::chrono::milliseconds(250)) {
        recentRobotPose = robotPose->pose;
        const double dt = std::chrono::duration<double>(timestamp - robotPose->timestamp).count();
        recentRobotPose->setTheta(robotPose->pose.getRotation().value() +
                                  units::angle::radian_t(robotPose->angularVelocity * dt));
    }
    auto seed = filter.poseAt(timestamp);
    const bool recentVision =
        lastVisionTime && (timestamp >= *lastVisionTime
                               ? timestamp - *lastVisionTime
                               : *lastVisionTime - timestamp) <= std::chrono::milliseconds(750);
    if (!recentVision) seed.reset();
    if (recentRobotPose) seed = Pose3d(*recentRobotPose);
    auto match =
        matcher.match(cameraId, camera, update, tagPoses, estimator.getFieldLayout(), seed);
    if (!match.seed) {
        return result;
    }
    const auto values = pose_math::components(*match.seed);
    const Pose2d seed2d(match.seed->getX(), match.seed->getY(), units::angle::radian_t(values[5]));
    result.raw = solve(estimator, camera, update, match.tags, settings, seed2d, recentRobotPose);
    const auto noise = result.raw ? estimatePoseMeasurementNoise(
                                        *result.raw, camera, estimator.getFieldLayout(), match.tags)
                                  : std::nullopt;
    if (result.raw && !noise) {
        if (!lastNoiseWarning || timestamp - *lastNoiseWarning >= std::chrono::seconds(5)) {
            if (const auto logger = Logger::get("RobotPoseTracker"))
                logger->warn("Invalid tag corner geometry; measurement rejected");
            lastNoiseWarning = timestamp;
        }
    }
    if (!result.raw || !noise || !filter.update(timestamp, result.raw->pose, *noise)) {
        result.raw.reset();
        return result;
    }
    if (!lastVisionTime || timestamp >= *lastVisionTime) {
        lastEstimate = result.raw;
        lastCameraId = cameraId;
        lastVisionTime = timestamp;
        if (const auto filtered = filter.poseAt(timestamp)) {
            auto measurement = *result.raw;
            measurement.pose = *filtered;
            pendingMeasurement =
                RobotPoseMeasurement{timestamp, std::move(measurement), cameraId, result.raw->pose};
        }
    }
    matcher.commit(std::move(match));
    result.filtered =
        filteredAt(lastVisionTime && *lastVisionTime > timestamp ? *lastVisionTime : timestamp);
    return result;
}

void RobotPoseTracker::setRobotMode(ExternalMode mode) {
    std::lock_guard lock(mutex);
    externalMode = mode;
    if (mode == ExternalMode::InternalOnly) robotPose.reset();
}

bool RobotPoseTracker::setRobotPose(PoseKalmanFilter::TimePoint timestamp, const Pose2d& pose,
                                    double forwardVelocity, double leftVelocity,
                                    double angularVelocity) {
    std::lock_guard lock(mutex);
    if (externalMode == ExternalMode::InternalOnly ||
        (robotPose && timestamp <= robotPose->timestamp))
        return false;
    const double heading = pose.getRotation().value().value();
    const double cosine = std::cos(heading), sine = std::sin(heading);
    const std::array<double, 3> velocity{cosine * forwardVelocity - sine * leftVelocity,
                                         sine * forwardVelocity + cosine * leftVelocity,
                                         angularVelocity};
    const auto previous = filter.poseAt(timestamp);
    if (!filter.updateExternal(timestamp, pose, velocity, externalMode)) return false;
    if (previous && pose_math::planarDistance(*previous, Pose3d(pose)) > 1.0)
        matcher = PoseObservationMatcher{};
    robotPose = RobotPoseSample{timestamp, pose, angularVelocity};
    if (lastVisionTime && !filter.hasVisionAt(*lastVisionTime)) {
        lastVisionTime.reset();
        lastEstimate.reset();
    }
    if (pendingMeasurement) {
        if (!filter.hasVisionAt(pendingMeasurement->captureTime))
            pendingMeasurement.reset();
        else if (const auto current = filter.poseAt(pendingMeasurement->captureTime))
            pendingMeasurement->estimate.pose = *current;
    }
    return true;
}

void RobotPoseTracker::clearRobotPose() {
    std::lock_guard lock(mutex);
    robotPose.reset();
    externalMode = ExternalMode::InternalOnly;
}

void RobotPoseTracker::clearCamera(const std::string& cameraId) {
    std::lock_guard lock(mutex);
    if (pendingMeasurement && pendingMeasurement->cameraId == cameraId) pendingMeasurement.reset();
}

void RobotPoseTracker::reset() {
    std::lock_guard lock(mutex);
    filter = PoseKalmanFilter{};
    matcher = PoseObservationMatcher{};
    lastEstimate.reset();
    lastVisionTime.reset();
    lastCameraId.clear();
    lastNoiseWarning.reset();
    robotPose.reset();
    pendingMeasurement.reset();
    externalMode = ExternalMode::InternalOnly;
}

std::optional<RobotPoseMeasurement> RobotPoseTracker::takeMeasurement(
    PoseKalmanFilter::TimePoint now) {
    std::lock_guard lock(mutex);
    auto result = std::move(pendingMeasurement);
    pendingMeasurement.reset();
    if (result &&
        (now < result->captureTime || now - result->captureTime > std::chrono::milliseconds(250)))
        return std::nullopt;
    return result;
}
