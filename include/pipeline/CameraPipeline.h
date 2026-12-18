#pragma once

#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_set>

#include <nlohmann/json.hpp>

#include "math/geometry/Transform3d.h"
#include "mjpeg/MJPEGWriter.h"
#include "pipeline/Pipeline.h"
#include "vision/CalibratedCamera.h"

class CameraPipeline final : public Pipeline
{
public:
    CameraPipeline(CameraDevice device, CameraSettings settings, MJPEGWriter &stream);
    ~CameraPipeline() override;

    const std::string &getId() const override { return id; }
    void start() override;
    void stop() override;
    nlohmann::json snapshot() const override;

    void updateDevice(CameraDevice device);
    CameraSettings getCameraSettings() const;
    void setCameraSettings(CameraSettings settings);
    void setRobotToCamera(Transform3d transform);
    ApriltagDetectorSettings getDetectionSettings() const;
    void setDetectionSettings(ApriltagDetectorSettings settings,
                              std::optional<std::unordered_set<uint8_t>> tagIds = std::nullopt);

private:
    void run(std::stop_token stopToken);
    nlohmann::json makeSnapshot(bool connected, int width, int height, double fps,
                                double latencyMs, uint64_t frames,
                                const nlohmann::json &targets,
                                nlohmann::json robotPose = nullptr) const;

    const std::string id;
    MJPEGWriter &stream;
    mutable std::mutex mutex;
    CameraSettings cameraSettings;
    Transform3d robotToCamera;
    ApriltagDetectorSettings detectionSettings;
    std::unordered_set<uint8_t> tagIds;
    std::jthread worker;
    nlohmann::json lastSnapshot;
    bool active = false;
};
