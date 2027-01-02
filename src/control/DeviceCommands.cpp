#include <stdexcept>
#include <utility>

#include "control/CameraIdentityPersistence.h"
#include "control/DeviceController.h"
#include "control/DeviceWebSocket.h"
#include "control/RealtimeTelemetryPublisher.h"
#include "control/SettingsValidation.h"
#include "mjpeg/MJPEGWriter.h"
#include "pipeline/CameraPipeline.h"

#ifndef _WIN32
#include <unistd.h>
#endif

DeviceMaintenanceAction DeviceController::processCommands(
    const std::atomic_bool& webServerRunning) {
    robotLink.tick(poseTracker);
    webSocket.pollLogs();
    for (const DeviceWebSocket::ClientMessage& message : webSocket.takeClientMessages()) {
        try {
            switch (message.type) {
            case ClientMessageType::RESTART_SOFTWARE: {
                if (!webServerRunning)
                    throw std::runtime_error(
                        "WebSocket server is not running; maintenance cancelled");

                message.respond(true);
                return DeviceMaintenanceAction::RESTART_SOFTWARE;
            }
            case ClientMessageType::REBOOT_DEVICE: {
                if (!webServerRunning)
                    throw std::runtime_error(
                        "WebSocket server is not running; maintenance cancelled");

#ifdef _WIN32
                throw std::invalid_argument("Device reboot is not supported on Windows");
#else
                if (access("/sbin/reboot", X_OK) != 0)
                    throw std::invalid_argument("Device reboot is unavailable");
#endif
                message.respond(true);
                return DeviceMaintenanceAction::REBOOT_DEVICE;
            }
            case ClientMessageType::FACTORY_RESET: {
                resetSettings();
                message.respond(true);
                webSocket.broadcastState(snapshot());
            } break;
            case ClientMessageType::IMPORT_SETTINGS: {
                importArchive(message.payload.at("archive").get_binary());
                message.respond(true);
                webSocket.broadcastState(snapshot());
            } break;
            case ClientMessageType::EXPORT_SETTINGS: {
                message.respondSuccessAndSend(
                    {{"type", ServerMessageType::SETTINGS_ARCHIVE},
                     {"archive", nlohmann::json::binary(exportArchive())}});
            } break;
            case ClientMessageType::UPDATE_GLOBAL_SETTINGS: {
                globalSettings->import(message.payload.at("settings"));
                message.respond(true);
                webSocket.broadcastState(snapshot());
            } break;
            default: {
                processCameraCommand(message);
            } break;
            }
        } catch (const std::exception& error) {
            message.respond(false, error.what());
        }
    }

    return DeviceMaintenanceAction::NONE;
}

void DeviceController::processCameraCommand(const DeviceWebSocket::ClientMessage& message) {
    const std::string cameraId = message.payload.at("cameraId").get<std::string>();
    const auto savedIt = preferences.find(cameraId);
    if (savedIt == preferences.end())
        throw std::invalid_argument("The requested camera is not in the discovered inventory");
    CameraPreferences& saved = savedIt->second;
    const auto pipeline = pipelines.find(cameraId);

    switch (message.type) {
    case ClientMessageType::ACTIVATE_CAMERA: {
        saved.active = true;
        saved.configured = true;
        ensurePipeline(cameraId);
        persist();
        message.respond(true);
    } break;
    case ClientMessageType::DEACTIVATE_CAMERA: {
        saved.active = false;
        if (pipeline != pipelines.end()) {
            realtimeTelemetry.remove(cameraId);
            pipeline->second->stop();
            pipelines.erase(pipeline);
        }
        stream.unregisterCamera(cameraId);
        persist();
        message.respond(true);
    } break;
    case ClientMessageType::SET_CAMERA_DISPLAY_NAME: {
        const std::string nextName = cameraDisplayNameFromJson(message.payload.at("name"));
        const std::string previousName = saved.displayName;
        const bool previouslyConfigured = saved.configured;
        saved.displayName = nextName;
        saved.configured = true;
        if (!camera_preferences::save(configFile, preferences)) {
            saved.displayName = previousName;
            saved.configured = previouslyConfigured;
            throw std::runtime_error("Unable to persist camera settings");
        }
        message.respond(true);
        webSocket.broadcastState(snapshot());
    } break;
    case ClientMessageType::UPDATE_CAMERA_SETTINGS: {
        if (pipeline == pipelines.end())
            throw std::invalid_argument("Activate this camera before changing its settings");

        auto& camera = dynamic_cast<CameraPipeline&>(*pipeline->second);
        setCameraSettings(saved, camera, message.payload.at("settings"));
        message.respond(true);
    } break;
    case ClientMessageType::UPDATE_DETECTION_SETTINGS: {
        if (pipeline == pipelines.end())
            throw std::invalid_argument("Activate this camera before changing its settings");

        auto& camera = dynamic_cast<CameraPipeline&>(*pipeline->second);
        setDetectionSettings(saved, camera, message.payload.at("settings"));
        message.respond(true);
    } break;
    default:
        throw std::invalid_argument("Unknown request type");
    }
}

void DeviceController::setCameraSettings(CameraData& saved, CameraPipeline& pipeline,
                                         const nlohmann::json& settings) {
    CameraSettings next = pipeline.getCameraSettings();
    Transform3d nextRobotToCamera = saved.robotToCamera;
    if (settings.contains("robotToCamera"))
        nextRobotToCamera = camera_preferences::robotToCameraFromJson(settings.at("robotToCamera"),
                                                                      saved.robotToCamera);
    const auto& modes = next.device.supportedModes.empty() ? saved.device.supportedModes
                                                           : next.device.supportedModes;
    next.modeIndex =
        static_cast<uint8_t>(readInteger(settings, "modeIndex", next.modeIndex, 0,
                                         modes.empty() ? 255 : static_cast<int>(modes.size()) - 1));
    next.autoExposure = readBoolean(settings, "autoExposure", next.autoExposure);
    const auto& ranges = saved.device.controlRanges;
    next.exposure = readInteger(settings, "exposure", next.exposure,
                                ranges.exposure ? ranges.exposure->minimum : -32768,
                                ranges.exposure ? ranges.exposure->maximum : 32767);
    next.brightness = readInteger(settings, "brightness", next.brightness,
                                  ranges.brightness ? ranges.brightness->minimum : -32768,
                                  ranges.brightness ? ranges.brightness->maximum : 32767);
    next.gain =
        readInteger(settings, "gain", next.gain, ranges.gain ? ranges.gain->minimum : -32768,
                    ranges.gain ? ranges.gain->maximum : 32767);
    next.backlightCompensation = static_cast<BacklightCompensation>(readInteger(
        settings, "backlightCompensation", static_cast<uint8_t>(next.backlightCompensation),
        ranges.backlightCompensation ? ranges.backlightCompensation->minimum : 0,
        ranges.backlightCompensation ? ranges.backlightCompensation->maximum : 2));
    auto calibration = saved.calibration;
    if (settings.contains("calibration")) {
        calibration = cameraCalibrationFromJson(settings.at("calibration"), saved.calibration);
        if (calibration && !calibration->width && !calibration->height && !modes.empty()) {
            const auto& mode = modes.at(next.modeIndex);
            calibration->width = mode.width;
            calibration->height = mode.height;
        }
    }
    auto streamSettings = saved.stream;
    if (settings.contains("stream"))
        streamSettings = streamSettingsFromJson(settings.at("stream"), streamSettings);
    if (!modes.empty()) {
        const auto& mode = modes.at(next.modeIndex);
        streamSettings =
            boundedStreamSettings(streamSettings, mode.width, mode.height, mode.framerate);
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
    if (!saved.calibration) {
        saved.detection.poseEstimation = false;
        pipeline.setDetectionSettings(saved.detection, saved.tagIds);
    }
    persist();
    webSocket.broadcastState(snapshot());
}

void DeviceController::setDetectionSettings(CameraPreferences& saved, CameraPipeline& pipeline,
                                            const nlohmann::json& settings) {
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
