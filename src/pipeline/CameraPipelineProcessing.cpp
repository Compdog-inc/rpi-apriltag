#include "pipeline/CameraPipeline.h"
#include "pipeline/PoseOutput.h"

#include "apriltag/ApriltagPoseEstimator.h"
#include "stream/StreamDecorator.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace
{
    nlohmann::json poseToJson(const Translation3d &translation, const Rotation3d &rotation)
    {
        return {
            {"x", translation.getX().to<double>()},
            {"y", translation.getY().to<double>()},
            {"z", translation.getZ().to<double>()},
            {"roll", rotation.x().to<double>()},
            {"pitch", rotation.y().to<double>()},
            {"yaw", rotation.z().to<double>()},
        };
    }

    nlohmann::json transformToJson(const Transform3d &transform)
    {
        return poseToJson(transform.getTranslation(), transform.getRotation());
    }

    nlohmann::json pose3dToJson(const Pose3d &pose)
    {
        return poseToJson(pose.getTranslation(), pose.getRotation());
    }

    std::optional<EstimatedRobotPose> estimateSingleTagPose(
        ApriltagPoseEstimator &estimator, CalibratedCamera &camera,
        const CameraDetectionUpdate &update, const std::vector<ApriltagPoseEstimate> &tagPoses,
        const Pose2d &seed, const std::string &algorithm)
    {
        if (algorithm == "lowestAmbiguity")
            return estimator.estimateLowestAmbiguity(camera, update, tagPoses);
        if (algorithm == "closestToFloor")
            return estimator.estimateClosestToFloor(camera, update, tagPoses);
        if (algorithm == "closestToPose")
            return estimator.estimateClosestToPose(camera, update, tagPoses, seed);
        if (algorithm == "averagePose")
            return estimator.estimateAveragePose(camera, update, tagPoses);
        if (algorithm == "distanceTrigSolve")
        {
            estimator.updateRobotOrientation(update.timestamp, seed.getRotation());
            return estimator.estimateDistanceTrigSolve(camera, update, tagPoses);
        }
        return std::nullopt;
    }

    std::optional<EstimatedRobotPose> estimateRobotPose(
        ApriltagPoseEstimator &estimator, CalibratedCamera &camera,
        const CameraDetectionUpdate &update, std::vector<ApriltagPoseEstimate> &tagPoses,
        const ApriltagDetectorSettings &settings)
    {
        const auto seed = estimator.estimateClosestToFloor(camera, update, tagPoses);
        if (!seed)
            return std::nullopt;
        const Pose2d seedPose = seed->pose.toPose2d();
        estimator.tryAssignTagDiscriminators(tagPoses, camera, update, seedPose);
        if (!settings.alwaysUseSingleTagPoseEstimation && tagPoses.size() >= 2)
        {
            if (auto estimate = estimator.estimatePnp(camera, update, tagPoses))
                return estimate;
        }
        return estimateSingleTagPose(estimator, camera, update, tagPoses, seedPose,
                                     settings.singleTagPoseAlgorithm);
    }

    nlohmann::json robotPoseToJson(const EstimatedRobotPose &estimate, bool snapToFloor)
    {
        const Pose3d outputPose = robotPoseForOutput(estimate.pose, snapToFloor);
        nlohmann::json robotPose = pose3dToJson(outputPose);
        if (snapToFloor)
        {
            const auto rotation = outputPose.getRotation().getQuaternion().toRotationMatrix();
            robotPose["roll"] = 0.0;
            robotPose["pitch"] = 0.0;
            robotPose["yaw"] = std::atan2(rotation(1, 0), rotation(0, 0));
        }
        robotPose["tagCount"] = estimate.usedTags.size();
        robotPose["usedTags"] = nlohmann::json::array();
        for (const auto &tag : estimate.usedTags)
            robotPose["usedTags"].push_back(
                {{"id", tag.detection.id}, {"discriminator", tag.discriminator}});
        return robotPose;
    }
}

nlohmann::json CameraPipeline::makeTargets(
    const CameraDetectionUpdate &update,
    const std::vector<ApriltagPoseEstimate> &tagPoses,
    const ApriltagDetectorSettings &latestDetection)
{
    nlohmann::json targets = nlohmann::json::array();
    for (size_t index = 0; index < update.objects.size(); ++index)
    {
        const CameraDetectionObject &target = update.objects[index];
        nlohmann::json targetState = {
            {"id", target.id},
            {"yaw", target.yaw.to<double>() * 180.0 / std::numbers::pi},
            {"pitch", target.pitch.to<double>() * 180.0 / std::numbers::pi},
            {"area", target.area},
            {"confidence", target.confidence},
        };
        const auto pose = std::find_if(
            tagPoses.begin(), tagPoses.end(),
            [index](const ApriltagPoseEstimate &estimate)
            {
                return estimate.cameraObjectIndex == index;
            });
        if (latestDetection.poseEstimation && pose != tagPoses.end())
        {
            targetState["pose3d"] = transformToJson(pose->poseBest);
            targetState["discriminator"] = pose->discriminator;
        }
        targets.push_back(std::move(targetState));
    }
    return targets;
}

void CameraPipeline::processFrame(
    CalibratedCamera &calibratedCamera,
    CameraDetectionUpdate &update,
    const ApriltagDetectorSettings &latestDetection,
    ApriltagPoseEstimator &poseEstimator,
    const ApriltagFieldLayout &fieldLayout,
    std::vector<ApriltagPoseEstimate> &tagPoses,
    nlohmann::json &robotPose)
{
    robotPose = nullptr;
    if (!latestDetection.poseEstimation)
    {
        StreamDecorator::draw2DTagOutlines(update);
        return;
    }
    {
        std::lock_guard lock(mutex);
        calibratedCamera.setRobotToCamera(robotToCamera);
    }
    tagPoses = poseEstimator.estimateTagPoses(calibratedCamera, update);
    if (const auto estimate = estimateRobotPose(
            poseEstimator, calibratedCamera, update, tagPoses, latestDetection))
        robotPose = robotPoseToJson(*estimate, latestDetection.snapRobotPoseToFloor);
    StreamDecorator::draw3DTagOutlines(
        update, calibratedCamera, tagPoses, fieldLayout.getLocalTagCorners());
}

