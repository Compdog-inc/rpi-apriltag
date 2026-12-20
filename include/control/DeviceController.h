#pragma once

#include <atomic>
#include <chrono>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include "control/CameraMatching.h"
#include "control/DeviceState.h"
#include "control/RobotLink.h"
#include "control/GlobalSettings.h"
#include "pipeline/RobotPoseTracker.h"

class DeviceWebSocket;
class MJPEGWriter;
class RealtimeTelemetryPublisher;
class CameraPipeline;

class DeviceController
{
public:
    DeviceController(CameraPreferencesMap preferences, std::filesystem::path configFile,
                     MJPEGWriter &stream, DeviceWebSocket &webSocket,
                     RealtimeTelemetryPublisher &telemetry,
                     std::chrono::steady_clock::time_point processStarted,
                     std::shared_ptr<GlobalSettings> globalSettings = nullptr);

    void start();
    void stop();
    void discoverCameras();
    std::string processCommands(const std::atomic_bool &webServerRunning);
    nlohmann::json snapshot() const;

private:
    void ensurePipeline(const std::string &id);
    void persist() const;
    void resetSettings();
    std::vector<uint8_t> exportArchive() const;
    void importArchive(const std::vector<uint8_t> &archive);
    void importSettings(const nlohmann::json &document);
    void applyImportedPreferences(const std::string &id, const CameraPreferences &next);
    void processCameraCommand(const std::string &type, const nlohmann::json &command);
    bool updateDiscoveredCamera(const CameraDevice &device, const std::string &id);
    void setCameraSettings(CameraPreferences &saved, CameraPipeline &pipeline,
                           const nlohmann::json &settings);
    void setDetectionSettings(CameraPreferences &saved, CameraPipeline &pipeline,
                              const nlohmann::json &settings);

    CameraPreferencesMap preferences;
    std::filesystem::path configFile;
    std::shared_ptr<spdlog::logger> logger;
    MJPEGWriter &stream;
    DeviceWebSocket &webSocket;
    RealtimeTelemetryPublisher &realtimeTelemetry;
    std::chrono::steady_clock::time_point processStarted;
    RobotPoseTracker poseTracker;
    RobotLink robotLink;
    std::shared_ptr<GlobalSettings> globalSettings;
    std::unordered_set<std::string> connectedDevices;
    std::vector<std::string> serialDevices;
    PipelineMap pipelines;
    std::vector<CameraIdentity> lastDiscoveredIdentities;
    ApriltagFieldLayout fieldLayout;
    nlohmann::json fieldTags;
};
