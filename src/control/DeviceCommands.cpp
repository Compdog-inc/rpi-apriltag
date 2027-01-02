#include <algorithm>
#include <future>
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
    if (preferencesPersistence.due()) {
        try {
            flushPreferences();
        } catch (const std::exception& error) {
            logger->error("{}", error.what());
        }
    }
    globalSettings->flushIfDue();
    pollReplayJobs();
    for (const DeviceWebSocket::ClientMessage& message : webSocket.takeClientMessages()) {
        try {
            switch (message.type) {
            case ClientMessageType::RESTART_SOFTWARE: {
                if (!webServerRunning)
                    throw std::runtime_error(
                        "WebSocket server is not running; maintenance cancelled");

                flushPreferences();
                globalSettings->flush();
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
                flushPreferences();
                globalSettings->flush();
                message.respond(true);
                return DeviceMaintenanceAction::REBOOT_DEVICE;
            }
            case ClientMessageType::FACTORY_RESET: {
                resetSettings();
                preferencesPersistence.clear();
                message.respond(true);
                webSocket.broadcastState(snapshot());
            } break;
            case ClientMessageType::IMPORT_SETTINGS: {
                const auto& archive = message.payload.at("archive");
                if (archive.is_binary())
                    importArchive(archive.get_binary());
                else if (archive.is_array()) {
                    std::vector<uint8_t> bytes;
                    for (const auto& value : archive) {
                        if (!value.is_number_integer() || value.get<int>() < 0 ||
                            value.get<int>() > 255)
                            throw std::invalid_argument("Archive must contain bytes");
                        bytes.push_back(value.get<uint8_t>());
                    }
                    importArchive(bytes);
                } else
                    throw std::invalid_argument("Archive must contain bytes");
                message.respond(true);
                webSocket.broadcastState(snapshot());
            } break;
            case ClientMessageType::EXPORT_SETTINGS: {
                flushPreferences();
                globalSettings->flush();
                message.respondSuccessAndSend(
                    {{"type", ServerMessageType::SETTINGS_ARCHIVE},
                     {"id", message.id},
                     {"archive", nlohmann::json::binary(exportArchive())}});
            } break;
            case ClientMessageType::UPDATE_GLOBAL_SETTINGS: {
                const auto& settings = message.payload.at("settings");
                globalSettings->import(settings);
                replayRecorder->setMemoryLimitMb(globalSettings->replayMemoryLimit());
                syncFieldLayout();
                message.respond(true);
                webSocket.broadcastState(snapshot());
            } break;
            case ClientMessageType::LIST_REPLAYS: {
                refreshReplayList();
                message.send({{"type", ServerMessageType::REPLAYS},
                              {"id", message.id},
                              {"replays", replayList}});
                message.respond(true);
            } break;
            case ClientMessageType::RECORD_REPLAY: {
                const auto seconds = message.payload.value("seconds", 10.0);
                if (!std::isfinite(seconds) || seconds <= 0 || seconds > 3600)
                    throw std::invalid_argument(
                        "Replay duration must be between 0 and 3600 seconds");
                auto recorder = replayRecorder;
                replayJobs.push_back({message, std::async(std::launch::async, [recorder, seconds] {
                                          return recorder->record(seconds);
                                      })});
            } break;
            case ClientMessageType::GET_REPLAY: {
                const auto name = message.payload.at("name").get<std::string>();
                auto recorder = replayRecorder;
                replayJobs.push_back({message, std::async(std::launch::async, [recorder, name] {
                                          return nlohmann::json::binary(recorder->read(name));
                                      })});
            } break;
            case ClientMessageType::DELETE_REPLAY: {
                replayRecorder->remove(message.payload.at("name").get<std::string>());
                refreshReplayList();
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
    CameraData& saved = savedIt->second;
    const auto pipeline = pipelines.find(cameraId);

    switch (message.type) {
    case ClientMessageType::ACTIVATE_CAMERA: {
        saved.device.active = true;
        ensurePipeline(cameraId);
        persist();
        message.respond(true);
        webSocket.broadcastState(snapshot());
    } break;
    case ClientMessageType::DEACTIVATE_CAMERA: {
        saved.device.active = false;
        if (pipeline != pipelines.end()) {
            realtimeTelemetry.remove(cameraId);
            pipeline->second->stop();
            pipelines.erase(pipeline);
        }
        replayRecorder->deactivate(cameraId);
        stream.unregisterCamera(cameraId);
        CameraData inactive;
        inactive.device = saved.device;
        inactive.physicalId = saved.physicalId;
        inactive.cameraSettings.device = inactive.device;
        saved = std::move(inactive);
        persist();
        message.respond(true);
        webSocket.broadcastState(snapshot());
    } break;
    case ClientMessageType::SET_CAMERA_DISPLAY_NAME: {
        saved.displayName = cameraDisplayNameFromJson(message.payload.at("name"));
        if (pipeline != pipelines.end())
            dynamic_cast<CameraPipeline&>(*pipeline->second).setDisplayName(saved.displayName);
        persist();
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
    case ClientMessageType::UPDATE_CAMERA_CALIBRATION: {
        if (pipeline == pipelines.end())
            throw std::invalid_argument("Activate this camera before changing its settings");
        const auto parsed =
            cameraCalibrationsFromJson(nlohmann::json::array({message.payload.at("calibration")}));
        auto calibrations = saved.calibrations;
        for (const auto& calibration : parsed) {
            for (auto it = calibrations.begin(); it != calibrations.end();)
                if (it->width == calibration.width && it->height == calibration.height)
                    it = calibrations.erase(it);
                else
                    ++it;
            calibrations.insert(calibration);
        }
        saved.calibrations = calibrations;
        dynamic_cast<CameraPipeline&>(*pipeline->second).setCalibrations(std::move(calibrations));
        persist();
        message.respond(true);
        webSocket.broadcastState(snapshot());
    } break;
    case ClientMessageType::SET_ROBOT_TO_CAMERA: {
        const auto value = camera_preferences::robotToCameraFromJson(
            message.payload.at("robotToCamera"), saved.robotToCamera);
        saved.robotToCamera = value;
        if (pipeline != pipelines.end())
            dynamic_cast<CameraPipeline&>(*pipeline->second).setRobotToCamera(value);
        persist();
        message.respond(true);
        webSocket.broadcastState(snapshot());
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
    auto next = saved;
    next.cameraSettings = pipeline.getCameraSettings();
    camera_preferences::readCameraSettings(settings, next);
    saved = std::move(next);
    pipeline.setCameraSettings(saved.cameraSettings);
    pipeline.setRobotToCamera(saved.robotToCamera);
    pipeline.setCalibrations(saved.calibrations);
    if (saved.calibrations.empty()) {
        saved.detectionSettings.enablePoseEstimation = false;
        pipeline.setDetectionSettings(saved.detectionSettings);
    }
    persist();
    webSocket.broadcastState(snapshot());
}

void DeviceController::setDetectionSettings(CameraData& saved, CameraPipeline& pipeline,
                                            const nlohmann::json& settings) {
    ApriltagDetectorSettings next = pipeline.getDetectionSettings();
    camera_preferences::readDetectionSettings(settings, next);
    if (next.enablePoseEstimation && saved.calibrations.empty())
        throw std::invalid_argument("Add a camera calibration before enabling 3D AprilTag mode");
    saved.detectionSettings = next;
    pipeline.setDetectionSettings(next);
    persist();
    webSocket.broadcastState(snapshot());
}
