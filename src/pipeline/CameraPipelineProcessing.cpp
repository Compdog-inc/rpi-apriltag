#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

#include "apriltag/ApriltagPoseEstimator.h"
#include "pipeline/CameraPipeline.h"
#include "pipeline/PoseMath.h"
#include "pipeline/PoseOutput.h"
#include "pipeline/RobotPoseTracker.h"
#include "stream/StreamDecorator.h"

namespace {
    nlohmann::json poseToJson(const Translation3d& translation, const Rotation3d& rotation) {
        const auto values = pose_math::components(Pose3d(translation, rotation));
        return {
            {"x", values[0]},    {"y", values[1]},     {"z", values[2]},
            {"roll", values[3]}, {"pitch", values[4]}, {"yaw", values[5]},
        };
    }

    nlohmann::json transformToJson(const Transform3d& transform) {
        return poseToJson(transform.getTranslation(), transform.getRotation());
    }

    nlohmann::json pose3dToJson(const Pose3d& pose) {
        return poseToJson(pose.getTranslation(), pose.getRotation());
    }

    nlohmann::json robotPoseToJson(const EstimatedRobotPose& estimate, bool snapToFloor) {
        const Pose3d outputPose = robotPoseForOutput(estimate.pose, snapToFloor);
        nlohmann::json robotPose = pose3dToJson(outputPose);
        if (snapToFloor) {
            const auto rotation = outputPose.getRotation().getQuaternion().toRotationMatrix();
            robotPose["roll"] = 0.0;
            robotPose["pitch"] = 0.0;
            robotPose["yaw"] = std::atan2(rotation(1, 0), rotation(0, 0));
        }
        robotPose["tagCount"] = estimate.usedTags.size();
        robotPose["usedTags"] = nlohmann::json::array();
        for (const auto& tag : estimate.usedTags)
            robotPose["usedTags"].push_back(
                {{"id", tag.detection.id}, {"discriminator", tag.discriminator}});
        return robotPose;
    }
}  // namespace

nlohmann::json CameraPipeline::makeTargets(const CameraDetectionUpdate& update,
                                           const std::vector<ApriltagPoseEstimate>& tagPoses,
                                           const ApriltagDetectorSettings& latestDetection) {
    nlohmann::json targets = nlohmann::json::array();
    for (size_t index = 0; index < update.objects.size(); ++index) {
        const CameraDetectionObject& target = update.objects[index];
        nlohmann::json targetState = {
            {"id", target.id},
            {"yaw", target.yaw.to<double>() * 180.0 / std::numbers::pi},
            {"pitch", target.pitch.to<double>() * 180.0 / std::numbers::pi},
            {"area", target.area},
        };
        const auto pose = std::find_if(tagPoses.begin(), tagPoses.end(),
                                       [index](const ApriltagPoseEstimate& estimate) {
                                           return estimate.cameraObjectIndex == index;
                                       });
        if (latestDetection.enablePoseEstimation && pose != tagPoses.end()) {
            targetState["tag3d"] = {
                {"id", pose->id},
                {"discriminator", pose->discriminator},
                {"pose", transformToJson(pose->poseBest)},
            };
            targetState["ambiguity"] = pose->getAmbiguity();
        }
        targets.push_back(std::move(targetState));
    }
    return targets;
}

void CameraPipeline::processFrame(CalibratedCamera& calibratedCamera, CameraDetectionUpdate& update,
                                  const ApriltagDetectorSettings& latestDetection,
                                  ApriltagPoseEstimator& poseEstimator,
                                  const ApriltagFieldLayout& fieldLayout,
                                  std::vector<ApriltagPoseEstimate>& tagPoses,
                                  nlohmann::json& robotPose, nlohmann::json& rawRobotPose) {
    robotPose = nullptr;
    rawRobotPose = nullptr;
    if (!latestDetection.enablePoseEstimation || !calibratedCamera.hasCalibration()) {
        poseTracker.clearCamera(settings.device.id);
        StreamDecorator::draw2DTagOutlines(update);
        return;
    }
    {
        std::lock_guard lock(mutex);
        calibratedCamera.setRobotToCamera(settings.robotToCamera);
    }
    tagPoses = poseEstimator.estimateTagPoses(calibratedCamera, update);
    const auto tracked = poseTracker.update(settings.device.id, calibratedCamera, update, tagPoses,
                                            latestDetection, poseEstimator);
    if (tracked.raw) rawRobotPose = robotPoseToJson(*tracked.raw, false);
    if (tracked.raw && tracked.filtered) {
        robotPose = robotPoseToJson(*tracked.filtered, latestDetection.snapRobotPoseToFloor);
        robotPose["sourceCameraId"] = tracked.sourceCameraId;
    }
    StreamDecorator::draw3DTagOutlines(update, calibratedCamera, tagPoses,
                                       fieldLayout.getLocalTagCorners());
}
