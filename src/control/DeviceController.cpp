#include "control/DeviceController.h"

#include <stdexcept>
#include <utility>

#include "control/DeviceWebSocket.h"
#include "control/RealtimeTelemetryPublisher.h"
#include "logger.h"
#include "mjpeg/MJPEGWriter.h"
#include "pipeline/CameraPipeline.h"

DeviceController::DeviceController(CameraPreferencesMap preferences,
                                   std::filesystem::path configFile, MJPEGWriter& stream,
                                   DeviceWebSocket& webSocket,
                                   RealtimeTelemetryPublisher& telemetry,
                                   std::chrono::steady_clock::time_point processStarted,
                                   std::shared_ptr<GlobalSettings> globalSettings)
    : preferences(std::move(preferences)),
      configFile(std::move(configFile)),
      logger(Logger::get("DeviceController")),
      stream(stream),
      webSocket(webSocket),
      realtimeTelemetry(telemetry),
      processStarted(processStarted),
      robotLink(this->configFile.parent_path() / "robot.json"),
      globalSettings(globalSettings ? std::move(globalSettings)
                                    : std::make_shared<GlobalSettings>(
                                          this->configFile.parent_path() / "global.json")),
      fieldLayout(ApriltagFieldLayout::create2027OverrideFieldLayout()),
      fieldTags(nlohmann::json::array()) {
    for (const ApriltagFieldPosition& tag : fieldLayout.getAllTags()) {
        fieldTags.push_back({
            {"id", tag.id},
            {"discriminator", tag.discriminator},
            {"pose", camera_preferences::poseToJson(tag.pose)},
        });
    }
}

void DeviceController::start() {
    for (const auto& [id, saved] : preferences) {
        (void)saved;
        ensurePipeline(id);
    }
}

void DeviceController::ensurePipeline(const std::string& id) {
    CameraData& saved = preferences.at(id);
    if (!saved.device.active || pipelines.find(id) != pipelines.end()) return;
    CameraSettings settings = camera_preferences::makeCameraSettings(saved);
    if (!connectedDevices.contains(id)) settings.device.supportedModes.clear();
    auto pipeline =
        std::make_shared<CameraPipeline>(settings.device, settings, stream, poseTracker);
    saved.detectionSettings.enablePoseEstimation =
        saved.detectionSettings.enablePoseEstimation && saved.calibrations.size() > 0;
    pipeline->setDetectionSettings(saved.detectionSettings);
    pipeline->setRobotToCamera(saved.robotToCamera);
    pipeline->setCalibrations(saved.calibrations);
    pipeline->start();
    pipelines.emplace(id, pipeline);
    realtimeTelemetry.add(pipeline);
}

void DeviceController::persist() const {
    if (!camera_preferences::save(configFile, preferences))
        throw std::runtime_error("Unable to persist camera settings");
}

nlohmann::json DeviceController::snapshot() const {
    auto state = makeDeviceState(preferences, pipelines, connectedDevices, fieldLayout, fieldTags,
                                 processStarted);
    state["robot"] = robotLink.snapshot();
    state["robot"]["serialPorts"] = serialDevices;
    state["global"] = this->globalSettings->json();
    return state;
}

void DeviceController::stop() {
    for (auto& [id, pipeline] : pipelines) {
        pipeline->stop();
        stream.unregisterCamera(id);
    }
}

void DeviceController::resetSettings() {
    realtimeTelemetry.clear();
    for (auto& [id, pipeline] : pipelines) {
        pipeline->stop();
        stream.unregisterCamera(id);
    }
    pipelines.clear();
    preferences.clear();
    connectedDevices.clear();
    lastDiscoveredIdentities.clear();
    robotLink.reset(poseTracker);
    globalSettings->reset();
    poseTracker.reset();
    std::error_code error;
    std::filesystem::remove(configFile, error);
    if (error) throw std::runtime_error("Unable to remove camera settings: " + error.message());
}
