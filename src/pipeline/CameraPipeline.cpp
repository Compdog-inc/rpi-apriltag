#include "pipeline/CameraPipeline.h"
#include "pipeline/PoseOutput.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <numbers>
#include <stdexcept>

#include <opencv2/opencv.hpp>

#include "apriltag/ApriltagPoseEstimator.h"
#include "stream/StreamDecorator.h"

using namespace std::chrono_literals;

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
}

CameraPipeline::CameraPipeline(CameraDevice device, CameraSettings settings, MJPEGWriter &stream)
    : id(device.id), stream(stream), cameraSettings(std::move(settings))
{
    cameraSettings.device = std::move(device);
    lastSnapshot = makeSnapshot(false, 0, 0, 0.0, 0.0, 0, nlohmann::json::array());
}

CameraPipeline::~CameraPipeline()
{
    stop();
}

void CameraPipeline::start()
{
    std::lock_guard lock(mutex);
    if (active)
        return;
    active = true;
    stream.registerCamera(id, cameraSettings.device.name);
    worker = std::jthread([this](std::stop_token stopToken)
                          { run(stopToken); });
}

void CameraPipeline::stop()
{
    if (worker.joinable())
    {
        worker.request_stop();
        worker.join();
    }

    std::lock_guard lock(mutex);
    active = false;
}

void CameraPipeline::updateDevice(CameraDevice device)
{
    if (device.id != id)
        throw std::invalid_argument("A camera pipeline cannot change its camera identity");
    std::lock_guard lock(mutex);
    cameraSettings.device = std::move(device);
    if (cameraSettings.modeIndex >= cameraSettings.device.supportedModes.size())
        cameraSettings.modeIndex = 0;
}

CameraSettings CameraPipeline::getCameraSettings() const
{
    std::lock_guard lock(mutex);
    return cameraSettings;
}

void CameraPipeline::setCameraSettings(CameraSettings settings)
{
    std::lock_guard lock(mutex);
    settings.device = cameraSettings.device;
    cameraSettings = std::move(settings);
}

void CameraPipeline::setRobotToCamera(Transform3d transform)
{
    std::lock_guard lock(mutex);
    robotToCamera = std::move(transform);
}

ApriltagDetectorSettings CameraPipeline::getDetectionSettings() const
{
    std::lock_guard lock(mutex);
    return detectionSettings;
}

void CameraPipeline::setDetectionSettings(
    ApriltagDetectorSettings settings,
    std::optional<std::unordered_set<uint8_t>> nextTagIds)
{
    std::lock_guard lock(mutex);
    detectionSettings = settings;
    if (nextTagIds.has_value())
        tagIds = std::move(nextTagIds.value());
}

nlohmann::json CameraPipeline::snapshot() const
{
    std::lock_guard lock(mutex);
    return lastSnapshot;
}

nlohmann::json CameraPipeline::makeSnapshot(
    bool connected, int width, int height, double fps, double latencyMs,
    uint64_t frames, const nlohmann::json &targets, nlohmann::json robotPose) const
{
    const CameraSettings settings = cameraSettings;
    const ApriltagDetectorSettings detection = detectionSettings;
    std::vector<uint8_t> ids(tagIds.begin(), tagIds.end());
    std::sort(ids.begin(), ids.end());

    nlohmann::json modes = nlohmann::json::array();
    for (const CameraMode &mode : settings.device.supportedModes)
    {
        modes.push_back({
            {"width", mode.width},
            {"height", mode.height},
            {"framerate", mode.framerate},
            {"format", mode.format == CameraFormat::MJPEG ? "MJPEG" :
                           mode.format == CameraFormat::YUYV ? "YUYV" : "GRAY8"},
        });
    }

    return {
        {"camera",
         {
             {"id", id},
             {"name", settings.device.name},
             {"active", active},
             {"connected", connected},
             {"width", width},
             {"height", height},
             {"fps", fps},
             {"modes", std::move(modes)},
             {"settings",
              {
                  {"modeIndex", settings.modeIndex},
                  {"autoExposure", settings.autoExposure},
                  {"exposure", settings.exposure},
                  {"brightness", settings.brightness},
                  {"gain", settings.gain},
                  {"backlightCompensation", static_cast<uint8_t>(settings.backlightCompensation)},
              }},
         }},
        {"vision",
         {
             {"family", "Circle21h7"},
             {"settings",
              {
                  {"tagIds", ids},
                  {"decimate", detection.decimate},
                  {"blur", detection.blur},
                  {"threads", detection.threads},
                  {"decisionMargin", detection.decisionMargin},
                  {"refineEdges", detection.refineEdges},
                  {"poseEstimation", detection.poseEstimation},
                  {"snapRobotPoseToFloor", detection.snapRobotPoseToFloor},
                  {"alwaysUseSingleTagPoseEstimation", detection.alwaysUseSingleTagPoseEstimation},
                  {"singleTagPoseAlgorithm", detection.singleTagPoseAlgorithm},
              }},
             {"targets", targets},
              {"robotPose", std::move(robotPose)},
         }},
        {"metrics",
         {
             {"fps", fps},
             {"latencyMs", latencyMs},
             {"framesProcessed", frames},
         }},
    };
}

void CameraPipeline::run(std::stop_token stopToken)
{
    auto logger = Logger::get("CameraPipeline");
    const ApriltagFieldLayout fieldLayout = ApriltagFieldLayout::create2027OverrideFieldLayout();
    ApriltagPoseEstimator poseEstimator(fieldLayout);
    uint64_t framesProcessed = 0;
    auto fpsWindowStart = std::chrono::steady_clock::now();
    uint64_t fpsWindowFrames = 0;
    double currentFps = 0.0;
    nlohmann::json targets = nlohmann::json::array();
    nlohmann::json robotPose = nullptr;

    while (!stopToken.stop_requested())
    {
        CameraSettings desiredCamera;
        Transform3d desiredRobotToCamera;
        ApriltagDetectorSettings desiredDetection;
        std::unordered_set<uint8_t> desiredTagIds;
        {
            std::lock_guard lock(mutex);
            desiredCamera = cameraSettings;
            desiredRobotToCamera = robotToCamera;
            desiredDetection = detectionSettings;
            desiredTagIds = tagIds;
        }

        if (desiredCamera.device.supportedModes.empty())
        {
            stream.setDisconnected(id, desiredCamera.device.name);
            targets = nlohmann::json::array();
            robotPose = nullptr;
            {
                std::lock_guard lock(mutex);
                lastSnapshot = makeSnapshot(false, 0, 0, 0.0, 0.0, framesProcessed,
                                            targets, robotPose);
            }
            std::this_thread::sleep_for(500ms);
            continue;
        }

        try
        {
            Camera camera(desiredCamera);
            if (!camera.isOpened())
            {
                stream.setDisconnected(id, desiredCamera.device.name);
                targets = nlohmann::json::array();
                robotPose = nullptr;
                {
                    std::lock_guard lock(mutex);
                    lastSnapshot = makeSnapshot(false, 0, 0, 0.0, 0.0, framesProcessed,
                                                targets, robotPose);
                }
                std::this_thread::sleep_for(1s);
                continue;
            }

            const int width = std::max<int>(1, camera.getWidth());
            const int height = std::max<int>(1, camera.getHeight());
            const double focalLength = static_cast<double>(std::max(width, height));
            const Eigen::Matrix3d cameraMatrix = CalibratedCamera::createCameraMatrix(
                focalLength, focalLength, width / 2.0, height / 2.0);
            CalibratedCamera calibratedCamera(
                std::move(camera), desiredRobotToCamera, cameraMatrix, std::array<double, 8>{});
            calibratedCamera.setDetectorSettings(desiredDetection);
            calibratedCamera.setTagIdFilter(std::move(desiredTagIds));
            {
                std::lock_guard lock(mutex);
                lastSnapshot = makeSnapshot(true, width, height, 0.0, 0.0, framesProcessed, targets);
            }

            unsigned int missedFrames = 0;
            while (!stopToken.stop_requested() && missedFrames < 3)
            {
                CameraSettings latestCamera;
                ApriltagDetectorSettings latestDetection;
                std::unordered_set<uint8_t> latestTagIds;
                {
                    std::lock_guard lock(mutex);
                    latestCamera = cameraSettings;
                    latestDetection = detectionSettings;
                    latestTagIds = tagIds;
                }

                const bool cameraChanged =
                    latestCamera.device.path != desiredCamera.device.path ||
                    latestCamera.modeIndex != desiredCamera.modeIndex ||
                    latestCamera.autoExposure != desiredCamera.autoExposure ||
                    latestCamera.exposure != desiredCamera.exposure ||
                    latestCamera.brightness != desiredCamera.brightness ||
                    latestCamera.gain != desiredCamera.gain ||
                    latestCamera.backlightCompensation != desiredCamera.backlightCompensation;
                if (cameraChanged)
                {
                    if (!calibratedCamera.setCameraSettings(latestCamera))
                    {
                        ++missedFrames;
                        continue;
                    }
                    const int updatedWidth = std::max<int>(1, calibratedCamera.getWidth());
                    const int updatedHeight = std::max<int>(1, calibratedCamera.getHeight());
                    const double updatedFocalLength = static_cast<double>(std::max(updatedWidth, updatedHeight));
                    calibratedCamera.setCameraMatrix(CalibratedCamera::createCameraMatrix(
                        updatedFocalLength, updatedFocalLength,
                        updatedWidth / 2.0, updatedHeight / 2.0));
                    desiredCamera = latestCamera;
                }
                calibratedCamera.setDetectorSettings(latestDetection);
                calibratedCamera.setTagIdFilter(std::move(latestTagIds));

                const auto started = std::chrono::steady_clock::now();
                auto update = calibratedCamera.waitForUpdate();
                const double latencyMs = std::chrono::duration<double, std::milli>(
                                             std::chrono::steady_clock::now() - started)
                                             .count();
                if (!update.has_value())
                {
                    ++missedFrames;
                    continue;
                }
                missedFrames = 0;

                std::vector<ApriltagPoseEstimate> tagPoses;
                robotPose = nullptr;
                if (latestDetection.poseEstimation)
                {
                    {
                        std::lock_guard lock(mutex);
                        calibratedCamera.setRobotToCamera(robotToCamera);
                    }
                    tagPoses = poseEstimator.estimateTagPoses(calibratedCamera, *update);
                    if (const auto seed = poseEstimator.estimateClosestToFloor(
                            calibratedCamera, *update, tagPoses))
                    {
                        poseEstimator.tryAssignTagDiscriminators(
                            tagPoses, calibratedCamera, *update, seed->pose.toPose2d());

                        const auto estimateSingleTagPose = [&]()
                            -> std::optional<EstimatedRobotPose>
                        {
                            if (latestDetection.singleTagPoseAlgorithm == "lowestAmbiguity")
                                return poseEstimator.estimateLowestAmbiguity(
                                    calibratedCamera, *update, tagPoses);
                            if (latestDetection.singleTagPoseAlgorithm == "closestToFloor")
                                return poseEstimator.estimateClosestToFloor(
                                    calibratedCamera, *update, tagPoses);
                            if (latestDetection.singleTagPoseAlgorithm == "closestToPose")
                                return poseEstimator.estimateClosestToPose(
                                    calibratedCamera, *update, tagPoses, seed->pose.toPose2d());
                            if (latestDetection.singleTagPoseAlgorithm == "averagePose")
                                return poseEstimator.estimateAveragePose(
                                    calibratedCamera, *update, tagPoses);
                            if (latestDetection.singleTagPoseAlgorithm == "distanceTrigSolve")
                            {
                                poseEstimator.updateRobotOrientation(
                                    update->timestamp, seed->pose.toPose2d().getRotation());
                                return poseEstimator.estimateDistanceTrigSolve(
                                    calibratedCamera, *update, tagPoses);
                            }
                            return std::nullopt;
                        };

                        std::optional<EstimatedRobotPose> estimate;
                        if (latestDetection.alwaysUseSingleTagPoseEstimation ||
                            tagPoses.size() < 2)
                        {
                            estimate = estimateSingleTagPose();
                        }
                        else
                        {
                            estimate = poseEstimator.estimatePnp(
                                calibratedCamera, *update, tagPoses);
                            if (!estimate)
                                estimate = estimateSingleTagPose();
                        }
                        if (estimate)
                        {
                            const Pose3d outputPose = robotPoseForOutput(
                                estimate->pose, latestDetection.snapRobotPoseToFloor);
                            robotPose = pose3dToJson(outputPose);
                            if (latestDetection.snapRobotPoseToFloor)
                            {
                                const auto rotation = outputPose.getRotation().getQuaternion().toRotationMatrix();
                                robotPose["roll"] = 0.0;
                                robotPose["pitch"] = 0.0;
                                robotPose["yaw"] = std::atan2(rotation(1, 0), rotation(0, 0));
                            }
                            robotPose["tagCount"] = estimate->usedTags.size();
                            robotPose["usedTags"] = nlohmann::json::array();
                            for (const auto &tag : estimate->usedTags)
                                robotPose["usedTags"].push_back(
                                    {{"id", tag.detection.id}, {"discriminator", tag.discriminator}});
                        }
                    }
                    StreamDecorator::draw3DTagOutlines(
                        *update, calibratedCamera, tagPoses, fieldLayout.getLocalTagCorners());
                }
                else
                {
                    StreamDecorator::draw2DTagOutlines(*update);
                }
                stream.write(id, update->bgrFrame);

                targets = nlohmann::json::array();
                for (size_t index = 0; index < update->objects.size(); ++index)
                {
                    const CameraDetectionObject &target = update->objects[index];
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
                ++framesProcessed;
                ++fpsWindowFrames;

                const auto now = std::chrono::steady_clock::now();
                if (now - fpsWindowStart >= 1s)
                {
                    currentFps = static_cast<double>(fpsWindowFrames) /
                                 std::chrono::duration<double>(now - fpsWindowStart).count();
                    fpsWindowFrames = 0;
                    fpsWindowStart = now;
                }

                std::lock_guard lock(mutex);
                lastSnapshot = makeSnapshot(true, calibratedCamera.getWidth(),
                                             calibratedCamera.getHeight(), currentFps,
                                             latencyMs, framesProcessed, targets, robotPose);
            }

            if (!stopToken.stop_requested())
            {
                stream.setDisconnected(id, desiredCamera.device.name);
                targets = nlohmann::json::array();
                robotPose = nullptr;
                std::lock_guard lock(mutex);
                lastSnapshot = makeSnapshot(false, 0, 0, 0.0, 0.0, framesProcessed,
                                            targets, robotPose);
            }
        }
        catch (const std::exception &error)
        {
            logger->error("Camera pipeline '{}' stopped: {}", id, error.what());
            stream.setDisconnected(id, desiredCamera.device.name);
            targets = nlohmann::json::array();
            robotPose = nullptr;
            std::lock_guard lock(mutex);
            lastSnapshot = makeSnapshot(false, 0, 0, 0.0, 0.0, framesProcessed,
                                        targets, robotPose);
        }

        if (!stopToken.stop_requested())
            std::this_thread::sleep_for(1s);
    }
}
