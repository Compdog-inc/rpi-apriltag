#include "pipeline/CameraPipeline.h"

#include <chrono>
#include <stdexcept>
#include <utility>

#include "apriltag/ApriltagPoseEstimator.h"
#include "control/ReplayRecorder.h"
#include "pipeline/RobotPoseTracker.h"

using namespace std::chrono_literals;

CameraPipeline::CameraPipeline(CameraData camera, MJPEGWriter& stream,
                               RobotPoseTracker& poseTracker, ApriltagFieldLayout layout)
    : stream(stream),
      poseTracker(poseTracker),
      settings(std::move(camera)),
      fieldLayout(std::move(layout)) {
    lastSnapshot = makeSnapshot(false, 0, 0, 0.0, 0.0, 0, nlohmann::json::array());
}

CameraPipeline::~CameraPipeline() {
    stop();
}

void CameraPipeline::start() {
    std::lock_guard lock(mutex);
    if (worker.joinable()) return;
    settings.device.active = true;
    stream.registerCamera(settings.device.id, settings.device.name);
    worker = std::jthread([this](std::stop_token stopToken) { run(stopToken); });
}

void CameraPipeline::stop() {
    if (worker.joinable()) {
        worker.request_stop();
        worker.join();
    }

    poseTracker.clearCamera(settings.device.id);
    std::lock_guard lock(mutex);
    settings.device.active = false;
}

void CameraPipeline::updateDevice(CameraDevice device) {
    if (device.id != settings.device.id)
        throw std::invalid_argument("A camera pipeline cannot change its camera identity");
    std::lock_guard lock(mutex);
    settings.cameraSettings.device = device;
    settings.device = std::move(device);
}

void CameraPipeline::setDisplayName(std::string name) {
    std::lock_guard lock(mutex);
    settings.displayName = std::move(name);
    if (lastSnapshot.is_object()) lastSnapshot["displayName"] = settings.displayName;
}

void CameraPipeline::setProfiling(std::shared_ptr<pipeline_profiling::Aggregate> value) {
    std::lock_guard lock(mutex);
    profiling = std::move(value);
}

void CameraPipeline::setFieldLayout(ApriltagFieldLayout layout) {
    std::lock_guard lock(mutex);
    fieldLayout = std::move(layout);
}

CameraSettings CameraPipeline::getCameraSettings() const {
    std::lock_guard lock(mutex);
    return settings.cameraSettings;
}

void CameraPipeline::setCameraSettings(CameraSettings settings) {
    std::lock_guard lock(mutex);
    this->settings.cameraSettings = std::move(settings);
}

void CameraPipeline::setRobotToCamera(Transform3d robotToCamera) {
    std::lock_guard lock(mutex);
    this->settings.robotToCamera = std::move(robotToCamera);
}

void CameraPipeline::setCalibrations(
    std::unordered_set<CameraCalibration, CameraCalibrationHash> next) {
    std::lock_guard lock(mutex);
    this->settings.calibrations = std::move(next);
}

ApriltagDetectorSettings CameraPipeline::getDetectionSettings() const {
    std::lock_guard lock(mutex);
    return settings.detectionSettings;
}

void CameraPipeline::setDetectionSettings(ApriltagDetectorSettings settings) {
    std::lock_guard lock(mutex);
    this->settings.detectionSettings = std::move(settings);
}

void CameraPipeline::setReplayRecorder(std::shared_ptr<ReplayRecorder> recorder) {
    std::lock_guard lock(mutex);
    replayRecorder = std::move(recorder);
}

nlohmann::json CameraPipeline::snapshot() const {
    std::lock_guard lock(mutex);
    return lastSnapshot;
}

CameraData CameraPipeline::readDesiredSettings() const {
    std::lock_guard lock(mutex);
    return settings;
}

void CameraPipeline::publishDisconnected(RunState& state) {
    poseTracker.clearCamera(settings.device.id);
    state.targets = nlohmann::json::array();
    state.robotPose = nullptr;
    state.rawRobotPose = nullptr;
    std::lock_guard lock(mutex);
    lastSnapshot = makeSnapshot(false, 0, 0, 0.0, 0.0, state.framesProcessed, state.targets,
                                state.robotPose, state.rawRobotPose);
}

void CameraPipeline::run(std::stop_token stopToken) {
    auto logger = Logger::get("CameraPipeline");
    RunState state;

    while (!stopToken.stop_requested()) {
        CameraData desired = readDesiredSettings();
        ApriltagFieldLayout layout = [&] {
            std::lock_guard lock(mutex);
            return fieldLayout;
        }();
        ApriltagPoseEstimator poseEstimator(layout);

        if (desired.device.supportedModes.empty()) {
            stream.setDisconnected(desired.device.id, desired.device.name);
            publishDisconnected(state);
            std::this_thread::sleep_for(500ms);
            continue;
        }

        try {
            runCameraSession(desired, stopToken, poseEstimator, layout, state);
        } catch (const std::exception& error) {
            logger->error("Camera pipeline '{}' stopped: {}", desired.device.id, error.what());
            stream.setDisconnected(desired.device.id, desired.device.name);
            publishDisconnected(state);
        }

        if (!stopToken.stop_requested()) std::this_thread::sleep_for(1s);
    }
}
