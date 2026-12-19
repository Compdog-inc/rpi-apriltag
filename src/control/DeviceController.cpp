#include "control/DeviceController.h"

#include "control/DeviceWebSocket.h"
#include "control/RealtimeTelemetryPublisher.h"
#include "mjpeg/MJPEGWriter.h"
#include "pipeline/CameraPipeline.h"

#include <stdexcept>
#include <utility>

DeviceController::DeviceController(
    CameraPreferencesMap preferences, std::filesystem::path configFile,
    std::shared_ptr<spdlog::logger> logger, MJPEGWriter &stream,
    DeviceWebSocket &webSocket, RealtimeTelemetryPublisher &telemetry,
    std::chrono::steady_clock::time_point processStarted)
    : preferences(std::move(preferences)), configFile(std::move(configFile)),
      logger(std::move(logger)), stream(stream), webSocket(webSocket),
      realtimeTelemetry(telemetry), processStarted(processStarted),
      fieldLayout(ApriltagFieldLayout::create2027OverrideFieldLayout()),
      fieldTags(nlohmann::json::array())
{
    for (const ApriltagFieldPosition &tag : fieldLayout.getAllTags())
    {
        fieldTags.push_back({
            {"id", tag.id},
            {"discriminator", tag.discriminator},
            {"pose", camera_preferences::poseToJson(tag.pose)},
        });
    }
}

void DeviceController::start()
{
    for (const auto &[id, saved] : preferences)
    {
        (void)saved;
        ensurePipeline(id);
    }
}

void DeviceController::ensurePipeline(const std::string &id)
{
    CameraPreferences &saved = preferences.at(id);
    if (!saved.active || pipelines.find(id) != pipelines.end())
        return;
    CameraSettings settings = camera_preferences::makeCameraSettings(saved);
    if (!connectedDevices.contains(id))
        settings.device.supportedModes.clear();
    auto pipeline = std::make_shared<CameraPipeline>(settings.device, settings, stream, poseTracker);
    pipeline->setDetectionSettings(saved.detection, saved.tagIds);
    pipeline->setRobotToCamera(saved.robotToCamera);
    pipeline->start();
    pipelines.emplace(id, pipeline);
    realtimeTelemetry.add(pipeline);
}

void DeviceController::persist() const
{
    if (!camera_preferences::save(configFile, preferences, logger))
        throw std::runtime_error("Unable to persist camera settings");
}

nlohmann::json DeviceController::snapshot() const
{
    return makeDeviceState(preferences, pipelines, connectedDevices, fieldLayout,
                           fieldTags, processStarted);
}

void DeviceController::stop()
{
    for (auto &[id, pipeline] : pipelines)
    {
        pipeline->stop();
        stream.unregisterCamera(id);
    }
}
