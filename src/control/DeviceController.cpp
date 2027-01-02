#include "control/DeviceController.h"

#include <stdexcept>
#include <utility>

#include "control/DeviceWebSocket.h"
#include "control/RealtimeTelemetryPublisher.h"
#include "control/ReplayRecorder.h"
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
      globalSettings(globalSettings ? std::move(globalSettings)
                                    : std::make_shared<GlobalSettings>(
                                          this->configFile.parent_path() / "global.json")),
      robotLink(this->globalSettings),
      fieldLayout(ApriltagFieldLayout::createFieldLayout(this->globalSettings->fieldLayout())),
      fieldTags(nlohmann::json::array()),
      replayRecorder(std::make_shared<ReplayRecorder>(this->configFile.parent_path() / "replay",
                                                      Logger::logFilePath())) {
    stream.setProfiling(profiling);
    webSocket.setProfiling(profiling);
    refreshReplayList();
    replayRecorder->setMemoryLimitMb(this->globalSettings->replayMemoryLimit());
    replayRecorder->setStateProvider([this] {
        std::lock_guard lock(replayStateMutex);
        return replayDeviceState;
    });
    robotLink.setReplayCallback([this](double seconds) {
        auto recorder = replayRecorder;
        robotReplayJobs.push_back(std::async(
            std::launch::async, [recorder, seconds] { return recorder->record(seconds); }));
    });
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
    saved.cameraSettings = settings;
    auto pipeline = std::make_shared<CameraPipeline>(saved, stream, poseTracker, fieldLayout);
    pipeline->setProfiling(profiling);
    replayRecorder->activate(id);
    pipeline->setReplayRecorder(replayRecorder);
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
    preferencesPersistence.mark();
}

void DeviceController::syncFieldLayout() {
    const auto name = globalSettings->fieldLayout();
    if (fieldLayout.getName() == name) return;
    fieldLayout = ApriltagFieldLayout::createFieldLayout(name);
    fieldTags = nlohmann::json::array();
    for (const auto& tag : fieldLayout.getAllTags())
        fieldTags.push_back({{"id", tag.id},
                             {"discriminator", tag.discriminator},
                             {"pose", camera_preferences::poseToJson(tag.pose)}});
    for (auto& [id, pipeline] : pipelines)
        dynamic_cast<CameraPipeline&>(*pipeline).setFieldLayout(fieldLayout);
}

void DeviceController::flushPreferences() const {
    if (!preferencesPersistence.pending()) return;
    if (!camera_preferences::save(configFile, preferences))
        throw std::runtime_error("Unable to persist camera settings");
    preferencesPersistence.clear();
}

nlohmann::json DeviceController::snapshot() const {
    auto state = makeDeviceState(preferences, pipelines, connectedDevices, fieldLayout, fieldTags,
                                 processStarted);
    auto robot = robotLink.snapshot();
    state["robotSerialPort"] = globalSettings->robotSerialPort();
    state["availableRobotSerialPorts"] = serialDevices;
    state["robotConnection"] = robot;
    state["keepRadioEnabled"] = globalSettings->keepRadioEnabled();
    state["availableFieldLayouts"] = ApriltagFieldLayout::availableFieldLayouts();
    state["replayMemoryLimit"] = globalSettings->replayMemoryLimit();
    state["replays"] = replayList;
    state["deviceMetrics"]["profiling"] = profiling->snapshot();
    {
        auto device = state;
        device.erase("availableCameras");
        device.erase("replays");
        std::lock_guard lock(replayStateMutex);
        replayDeviceState = std::move(device);
    }
    return state;
}

void DeviceController::stop() {
    for (auto& job : replayJobs)
        job.result.wait();
    for (auto& job : robotReplayJobs)
        job.wait();
    pollReplayJobs();
    globalSettings->flush();
    flushPreferences();
    for (auto& [id, pipeline] : pipelines) {
        pipeline->stop();
        stream.unregisterCamera(id);
    }
}

void DeviceController::pollReplayJobs() {
    for (auto it = robotReplayJobs.begin(); it != robotReplayJobs.end();) {
        if (it->wait_for(std::chrono::milliseconds(0)) != std::future_status::ready) {
            ++it;
            continue;
        }
        auto job = std::move(*it);
        it = robotReplayJobs.erase(it);
        try {
            job.get();
            refreshReplayList();
            webSocket.broadcastState(snapshot());
        } catch (const std::exception& error) {
            logger->error("Unable to record replay: {}", error.what());
        }
    }
    for (auto it = replayJobs.begin(); it != replayJobs.end();) {
        if (it->result.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready) {
            ++it;
            continue;
        }
        auto job = std::move(*it);
        it = replayJobs.erase(it);
        try {
            auto result = job.result.get();
            if (job.message.type == ClientMessageType::RECORD_REPLAY) {
                refreshReplayList();
                job.message.respondReplay(result);
                webSocket.broadcastState(snapshot());
            } else {
                const auto data = result.get_binary();
                const auto name = job.message.payload.at("name").get<std::string>();
                const size_t total = std::max<size_t>(
                    1, (data.size() + ReplayRecorder::chunkSize - 1) / ReplayRecorder::chunkSize);
                for (size_t index = 0; index < total; ++index) {
                    const size_t start = index * ReplayRecorder::chunkSize;
                    const size_t size = std::min(ReplayRecorder::chunkSize, data.size() - start);
                    std::vector<uint8_t> chunk(data.begin() + start, data.begin() + start + size);
                    job.message.send({{"type", ServerMessageType::REPLAY_DATA},
                                      {"id", job.message.id},
                                      {"name", name},
                                      {"index", index},
                                      {"total", total},
                                      {"data", nlohmann::json::binary(std::move(chunk))}});
                }
                job.message.respond(true);
            }
        } catch (const std::exception& error) {
            job.message.respond(false, error.what());
        }
    }
}

void DeviceController::refreshReplayList() {
    replayList = replayRecorder->list();
}

void DeviceController::resetSettings() {
    realtimeTelemetry.clear();
    for (auto& [id, pipeline] : pipelines) {
        pipeline->stop();
        stream.unregisterCamera(id);
        replayRecorder->deactivate(id);
    }
    pipelines.clear();
    preferences.clear();
    connectedDevices.clear();
    lastDiscoveredIdentities.clear();
    globalSettings->reset();
    replayRecorder->setMemoryLimitMb(globalSettings->replayMemoryLimit());
    robotLink.tick(poseTracker);
    poseTracker.reset();
    std::error_code error;
    std::filesystem::remove(configFile, error);
    if (error) throw std::runtime_error("Unable to remove camera settings: " + error.message());
}
