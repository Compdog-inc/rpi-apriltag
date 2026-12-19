#pragma once

#include <chrono>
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
#include "vision/StreamSettings.h"
#include "apriltag/ApriltagPoseEstimate.h"

class ApriltagPoseEstimator;
class ApriltagFieldLayout;
class RobotPoseTracker;
struct CameraDetectionUpdate;

class CameraPipeline final : public Pipeline
{
public:
    CameraPipeline(CameraDevice device, CameraSettings settings, MJPEGWriter &stream,
                   RobotPoseTracker &poseTracker);
    ~CameraPipeline() override;

    const std::string &getId() const override { return id; }
    void start() override;
    void stop() override;
    nlohmann::json snapshot() const override;

    void updateDevice(CameraDevice device);
    CameraSettings getCameraSettings() const;
    void setCameraSettings(CameraSettings settings);
    void setRobotToCamera(Transform3d transform);
    void setCalibration(std::optional<CameraCalibration> calibration);
    void setStreamSettings(StreamSettings settings);
    ApriltagDetectorSettings getDetectionSettings() const;
    void setDetectionSettings(ApriltagDetectorSettings settings,
                              std::optional<std::unordered_set<uint8_t>> tagIds = std::nullopt);

private:
    struct DesiredSettings
    {
        CameraSettings camera;
        Transform3d robotToCamera;
        ApriltagDetectorSettings detection;
        std::unordered_set<uint8_t> tagIds;
        std::optional<CameraCalibration> calibration;
        StreamSettings stream;
    };

    struct RunState
    {
        uint64_t framesProcessed = 0;
        std::chrono::steady_clock::time_point fpsWindowStart =
            std::chrono::steady_clock::now();
        uint64_t fpsWindowFrames = 0;
        double fps = 0.0;
        nlohmann::json targets = nlohmann::json::array();
        nlohmann::json robotPose = nullptr;
        nlohmann::json rawRobotPose = nullptr;
        StreamFrameProcessor streamProcessor;
    };

    void run(std::stop_token stopToken);
    DesiredSettings readDesiredSettings() const;
    void publishDisconnected(RunState &state);
    void runCameraSession(DesiredSettings &desired,
                          std::stop_token stopToken,
                          ApriltagPoseEstimator &poseEstimator,
                          const ApriltagFieldLayout &fieldLayout,
                          RunState &state);
    void processFrame(CalibratedCamera &calibratedCamera,
                      CameraDetectionUpdate &update,
                      const ApriltagDetectorSettings &latestDetection,
                      ApriltagPoseEstimator &poseEstimator,
                      const ApriltagFieldLayout &fieldLayout,
                      std::vector<ApriltagPoseEstimate> &tagPoses,
                      nlohmann::json &robotPose,
                      nlohmann::json &rawRobotPose);
    nlohmann::json makeTargets(const CameraDetectionUpdate &update,
                               const std::vector<ApriltagPoseEstimate> &tagPoses,
                               const ApriltagDetectorSettings &latestDetection);

    nlohmann::json makeSnapshot(bool connected, int width, int height, double fps,
                                double latencyMs, uint64_t frames,
                                const nlohmann::json &targets,
                                nlohmann::json robotPose = nullptr,
                                nlohmann::json rawRobotPose = nullptr) const;

    const std::string id;
    MJPEGWriter &stream;
    RobotPoseTracker &poseTracker;
    mutable std::mutex mutex;
    CameraSettings cameraSettings;
    Transform3d robotToCamera;
    ApriltagDetectorSettings detectionSettings;
    std::unordered_set<uint8_t> tagIds;
    std::optional<CameraCalibration> calibration;
    StreamSettings streamSettings;
    std::jthread worker;
    nlohmann::json lastSnapshot;
    bool active = false;
};
