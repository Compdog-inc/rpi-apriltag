#include "control/DeviceController.h"

#include "control/CameraIdentityPersistence.h"
#include "control/DeviceWebSocket.h"
#include "control/RealtimeTelemetryPublisher.h"
#include "control/SettingsValidation.h"
#include "mjpeg/MJPEGWriter.h"
#include "pipeline/CameraPipeline.h"

#include <stdexcept>
#include <utility>

#ifndef _WIN32
#include <unistd.h>
#endif

std::string DeviceController::processCommands(const std::atomic_bool &webServerRunning)
{
    robotLink.tick(poseTracker);
    webSocket.pollLogs();
    for (const nlohmann::json &command : webSocket.takeCommands())
    {
        const std::string requestId = command.value("requestId", std::string{});
        try
        {
            const std::string type = command.at("type").get<std::string>();
            if (type == "restartSoftware" || type == "rebootDevice")
            {
                if (!webServerRunning)
                    throw std::runtime_error("WebSocket server is not running; maintenance cancelled");
#ifdef _WIN32
                if (type == "rebootDevice")
                    throw std::invalid_argument("Device reboot is not supported on Windows");
#else
                if (type == "rebootDevice" && access("/sbin/reboot", X_OK) != 0)
                    throw std::invalid_argument("Device reboot is unavailable");
#endif
                webSocket.respond({{"type", "ack"}, {"requestId", requestId}, {"ok", true}});
                return type;
            }
            if (type == "importSettings")
                importSettings(command.at("settings"));
            else if (type == "setGlobalSettings")
            {
                globalSettings->import(command.at("settings"));
                webSocket.publish(snapshot());
            }
            else if (type == "exportSettingsArchive")
            {
                webSocket.respond({{"type", "settingsArchive"}, {"requestId", requestId},
                                   {"archive", nlohmann::json::binary(exportArchive())}});
                continue;
            }
            else if (type == "importSettingsArchive")
            {
                importArchive(command.at("archive").get_binary());
                webSocket.publish(snapshot());
            }
            else if (type == "factoryReset")
            {
                resetSettings();
                webSocket.publish(snapshot());
            }
            else if (type == "setRobotSerialPort")
            {
                robotLink.setPort(command.at("port").get<std::string>(), poseTracker);
                webSocket.publish(snapshot());
            }
            else
                processCameraCommand(type, command);

            webSocket.respond({{"type", "ack"}, {"requestId", requestId}, {"ok", true}});
        }
        catch (const std::exception &error)
        {
            webSocket.respond({
                {"type", "error"},
                {"requestId", requestId},
                {"message", error.what()},
            });
        }
    }
    return {};
}

void DeviceController::processCameraCommand(const std::string &type, const nlohmann::json &command)
{
    const std::string cameraId = command.at("cameraId").get<std::string>();
    const auto savedIt = preferences.find(cameraId);
    if (savedIt == preferences.end())
        throw std::invalid_argument("The requested camera is not in the discovered inventory");
    CameraPreferences &saved = savedIt->second;
    const auto pipeline = pipelines.find(cameraId);

    if (type == "activateCamera")
    {
        saved.active = true;
        saved.configured = true;
        ensurePipeline(cameraId);
        persist();
    }
    else if (type == "deactivateCamera")
    {
        saved.active = false;
        if (pipeline != pipelines.end())
        {
            realtimeTelemetry.remove(cameraId);
            pipeline->second->stop();
            pipelines.erase(pipeline);
        }
        stream.unregisterCamera(cameraId);
        persist();
    }
    else if (type == "renameCamera")
    {
        const std::string nextName = cameraDisplayNameFromJson(command.at("name"));
        const std::string previousName = saved.displayName;
        const bool previouslyConfigured = saved.configured;
        saved.displayName = nextName;
        saved.configured = true;
        if (!camera_preferences::save(configFile, preferences))
        {
            saved.displayName = previousName;
            saved.configured = previouslyConfigured;
            throw std::runtime_error("Unable to persist camera settings");
        }
        webSocket.publish(snapshot());
    }
    else if (type == "setCameraSettings" || type == "setDetectionSettings")
    {
        if (pipeline == pipelines.end())
            throw std::invalid_argument("Activate this camera before changing its settings");
        auto &camera = dynamic_cast<CameraPipeline &>(*pipeline->second);
        if (type == "setCameraSettings")
            setCameraSettings(saved, camera, command.at("settings"));
        else
            setDetectionSettings(saved, camera, command.at("settings"));
    }
    else
        throw std::invalid_argument("Unknown request type");
}

void DeviceController::setCameraSettings(CameraPreferences &saved, CameraPipeline &pipeline,
                                         const nlohmann::json &settings)
{
    CameraSettings next = pipeline.getCameraSettings();
    Transform3d nextRobotToCamera = saved.robotToCamera;
    if (settings.contains("robotToCamera"))
        nextRobotToCamera = camera_preferences::robotToCameraFromJson(
            settings.at("robotToCamera"), saved.robotToCamera);
    const auto &modes = next.device.supportedModes.empty() ? saved.device.supportedModes : next.device.supportedModes;
    next.modeIndex = static_cast<uint8_t>(readInteger(
        settings, "modeIndex", next.modeIndex, 0, modes.empty() ? 255 : static_cast<int>(modes.size()) - 1));
    next.autoExposure = readBoolean(settings, "autoExposure", next.autoExposure);
    const auto &ranges = saved.device.controlRanges;
    next.exposure = readInteger(settings, "exposure", next.exposure,
        ranges.exposure ? ranges.exposure->minimum : -32768, ranges.exposure ? ranges.exposure->maximum : 32767);
    next.brightness = readInteger(settings, "brightness", next.brightness,
        ranges.brightness ? ranges.brightness->minimum : -32768, ranges.brightness ? ranges.brightness->maximum : 32767);
    next.gain = readInteger(settings, "gain", next.gain,
        ranges.gain ? ranges.gain->minimum : -32768, ranges.gain ? ranges.gain->maximum : 32767);
    next.backlightCompensation = static_cast<BacklightCompensation>(readInteger(
        settings, "backlightCompensation", static_cast<uint8_t>(next.backlightCompensation),
        ranges.backlightCompensation ? ranges.backlightCompensation->minimum : 0,
        ranges.backlightCompensation ? ranges.backlightCompensation->maximum : 2));
    auto calibration = saved.calibration;
    if (settings.contains("calibration"))
    {
        calibration = cameraCalibrationFromJson(settings.at("calibration"), saved.calibration);
        if (calibration && !calibration->width && !calibration->height && !modes.empty())
        {
            const auto &mode = modes.at(next.modeIndex);
            calibration->width = mode.width;
            calibration->height = mode.height;
        }
    }
    auto streamSettings = saved.stream;
    if (settings.contains("stream"))
        streamSettings = streamSettingsFromJson(settings.at("stream"), streamSettings);
    if (!modes.empty())
    {
        const auto &mode = modes.at(next.modeIndex);
        streamSettings = boundedStreamSettings(streamSettings, mode.width, mode.height, mode.framerate);
    }
    pipeline.setCameraSettings(next);
    pipeline.setRobotToCamera(nextRobotToCamera);
    pipeline.setCalibration(calibration);
    pipeline.setStreamSettings(streamSettings);
    saved.modeIndex = next.modeIndex;
    saved.autoExposure = next.autoExposure;
    saved.exposure = next.exposure;
    saved.brightness = next.brightness;
    saved.gain = next.gain;
    saved.backlightCompensation = next.backlightCompensation;
    saved.robotToCamera = nextRobotToCamera;
    saved.calibration = std::move(calibration);
    saved.stream = streamSettings;
    if (!saved.calibration)
    {
        saved.detection.poseEstimation = false;
        pipeline.setDetectionSettings(saved.detection, saved.tagIds);
    }
    persist();
    webSocket.publish(snapshot());
}

void DeviceController::setDetectionSettings(CameraPreferences &saved, CameraPipeline &pipeline,
                                            const nlohmann::json &settings)
{
    ApriltagDetectorSettings next = pipeline.getDetectionSettings();
    auto nextTagIds = saved.tagIds;
    readDetectionSettings(settings, next, nextTagIds);
    if (next.poseEstimation && !saved.calibration)
        throw std::invalid_argument("Add a camera calibration before enabling 3D AprilTag mode");
    saved.tagIds = nextTagIds;
    saved.detection = next;
    pipeline.setDetectionSettings(next, std::move(nextTagIds));
    persist();
}
