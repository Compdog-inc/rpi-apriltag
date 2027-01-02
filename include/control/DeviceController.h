#pragma once

#include <atomic>
#include <chrono>
#include <filesystem>
#include <future>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include "control/CameraMatching.h"
#include "control/DeviceState.h"
#include "control/DeviceWebSocket.h"
#include "control/GlobalSettings.h"
#include "control/ReplayRecorder.h"
#include "control/RobotLink.h"
#include "control/SettingsPersistence.h"
#include "pipeline/PipelineProfiling.h"
#include "pipeline/RobotPoseTracker.h"

class MJPEGWriter;
class RealtimeTelemetryPublisher;
class CameraPipeline;

enum class DeviceMaintenanceAction {
    NONE,
    RESTART_SOFTWARE,
    REBOOT_DEVICE,
};

class DeviceController {
public:
    DeviceController(CameraPreferencesMap preferences, std::filesystem::path configFile,
                     MJPEGWriter& stream, DeviceWebSocket& webSocket,
                     RealtimeTelemetryPublisher& telemetry,
                     std::chrono::steady_clock::time_point processStarted,
                     std::shared_ptr<GlobalSettings> globalSettings = nullptr);

    void start();
    void stop();
    void discoverCameras();
    DeviceMaintenanceAction processCommands(const std::atomic_bool& webServerRunning);
    nlohmann::json snapshot() const;

private:
    void ensurePipeline(const std::string& id);
    void persist() const;
    void flushPreferences() const;
    void syncFieldLayout();
    void pollReplayJobs();
    void refreshReplayList();
    void resetSettings();
    std::vector<uint8_t> exportArchive() const;
    void importArchive(const std::vector<uint8_t>& archive);
    void importSettings(const nlohmann::json& document);
    void applyImportedPreferences(const std::string& id, const CameraData& next);
    void processCameraCommand(const DeviceWebSocket::ClientMessage& message);
    bool updateDiscoveredCamera(const CameraDevice& device, const std::string& id);
    void setCameraSettings(CameraData& saved, CameraPipeline& pipeline,
                           const nlohmann::json& settings);
    void setDetectionSettings(CameraData& saved, CameraPipeline& pipeline,
                              const nlohmann::json& settings);

    CameraPreferencesMap preferences;
    std::filesystem::path configFile;
    std::shared_ptr<spdlog::logger> logger;
    MJPEGWriter& stream;
    DeviceWebSocket& webSocket;
    RealtimeTelemetryPublisher& realtimeTelemetry;
    std::chrono::steady_clock::time_point processStarted;
    RobotPoseTracker poseTracker;
    std::shared_ptr<GlobalSettings> globalSettings;
    RobotLink robotLink;
    std::unordered_set<std::string> connectedDevices;
    std::vector<std::string> serialDevices;
    PipelineMap pipelines;
    std::vector<CameraIdentity> lastDiscoveredIdentities;
    ApriltagFieldLayout fieldLayout;
    nlohmann::json fieldTags;
    mutable SettingsPersistence preferencesPersistence;
    std::shared_ptr<ReplayRecorder> replayRecorder;
    mutable std::mutex replayStateMutex;
    mutable nlohmann::json replayDeviceState = nullptr;
    struct ReplayJob {
        DeviceWebSocket::ClientMessage message;
        std::future<nlohmann::json> result;
    };
    std::vector<ReplayJob> replayJobs;
    std::vector<std::future<nlohmann::json>> robotReplayJobs;
    nlohmann::json replayList = nlohmann::json::array();
    std::shared_ptr<pipeline_profiling::Aggregate> profiling =
        std::make_shared<pipeline_profiling::Aggregate>();
};
