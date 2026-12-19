#include "pipeline/CameraPipeline.h"

#include "apriltag/ApriltagPoseEstimator.h"
#include "pipeline/RobotPoseTracker.h"

#include <chrono>
#include <stdexcept>
#include <utility>

using namespace std::chrono_literals;

CameraPipeline::CameraPipeline(CameraDevice device, CameraSettings settings, MJPEGWriter &stream,
                               RobotPoseTracker &poseTracker)
    : id(device.id), stream(stream), poseTracker(poseTracker), cameraSettings(std::move(settings))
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

    poseTracker.clearCamera(id);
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

void CameraPipeline::setCalibration(std::optional<CameraCalibration> next)
{
    std::lock_guard lock(mutex);
    calibration = std::move(next);
}

void CameraPipeline::setStreamSettings(StreamSettings next)
{
    std::lock_guard lock(mutex);
    streamSettings = next;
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

CameraPipeline::DesiredSettings CameraPipeline::readDesiredSettings() const
{
    std::lock_guard lock(mutex);
    return {cameraSettings, robotToCamera, detectionSettings, tagIds, calibration, streamSettings};
}

void CameraPipeline::publishDisconnected(RunState &state)
{
    poseTracker.clearCamera(id);
    state.targets = nlohmann::json::array();
    state.robotPose = nullptr;
    state.rawRobotPose = nullptr;
    std::lock_guard lock(mutex);
    lastSnapshot = makeSnapshot(false, 0, 0, 0.0, 0.0, state.framesProcessed,
                                 state.targets, state.robotPose, state.rawRobotPose);
}

void CameraPipeline::run(std::stop_token stopToken)
{
    auto logger = Logger::get("CameraPipeline");
    const ApriltagFieldLayout fieldLayout = ApriltagFieldLayout::create2027OverrideFieldLayout();
    ApriltagPoseEstimator poseEstimator(fieldLayout);
    RunState state;

    while (!stopToken.stop_requested())
    {
        DesiredSettings desired = readDesiredSettings();

        if (desired.camera.device.supportedModes.empty())
        {
            stream.setDisconnected(id, desired.camera.device.name);
            publishDisconnected(state);
            std::this_thread::sleep_for(500ms);
            continue;
        }

        try
        {
            runCameraSession(desired, stopToken, poseEstimator, fieldLayout, state);
        }
        catch (const std::exception &error)
        {
            logger->error("Camera pipeline '{}' stopped: {}", id, error.what());
            stream.setDisconnected(id, desired.camera.device.name);
            publishDisconnected(state);
        }

        if (!stopToken.stop_requested())
            std::this_thread::sleep_for(1s);
    }
}
