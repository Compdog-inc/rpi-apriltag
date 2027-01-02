#pragma once

#include <chrono>
#include <mutex>
#include <nlohmann/json.hpp>
#include <optional>
#include <memory>
#include <string>
#include <thread>
#include <unordered_set>

#include "apriltag/ApriltagPoseEstimate.h"
#include "apriltag/ApriltagFieldLayout.h"
#include "control/CameraPreferences.h"
#include "math/geometry/Transform3d.h"
#include "mjpeg/MJPEGWriter.h"
#include "pipeline/Pipeline.h"
#include "pipeline/PipelineProfiling.h"
#include "vision/CalibratedCamera.h"
#include "vision/StreamSettings.h"

class ApriltagPoseEstimator;
class ApriltagFieldLayout;
class RobotPoseTracker;
struct CameraDetectionUpdate;
class ReplayRecorder;

class CameraPipeline final : public Pipeline {
public:
    CameraPipeline(CameraData camera, MJPEGWriter& stream, RobotPoseTracker& poseTracker,
                   ApriltagFieldLayout layout = ApriltagFieldLayout::create2027OverrideFieldLayout());
    ~CameraPipeline() override;

    const std::string& getId() const override {
        return settings.device.id;
    }
    void start() override;
    void stop() override;
    nlohmann::json snapshot() const override;

    void updateDevice(CameraDevice device);
    void setDisplayName(std::string name);
    void setFieldLayout(ApriltagFieldLayout layout);
    CameraSettings getCameraSettings() const;
    void setCameraSettings(CameraSettings settings);
    void setRobotToCamera(Transform3d robotToCamera);
    void setCalibrations(std::unordered_set<CameraCalibration, CameraCalibrationHash> calibrations);
    ApriltagDetectorSettings getDetectionSettings() const;
    void setDetectionSettings(ApriltagDetectorSettings settings);
    void setReplayRecorder(std::shared_ptr<ReplayRecorder> recorder);
    void setProfiling(std::shared_ptr<pipeline_profiling::Aggregate> profiling);

private:
    struct RunState {
        uint64_t framesProcessed = 0;
        std::chrono::steady_clock::time_point fpsWindowStart = std::chrono::steady_clock::now();
        uint64_t fpsWindowFrames = 0;
        double fps = 0.0;
        nlohmann::json targets = nlohmann::json::array();
        nlohmann::json robotPose = nullptr;
        nlohmann::json rawRobotPose = nullptr;
        StreamFrameProcessor streamProcessor;
    };

    void run(std::stop_token stopToken);
    CameraData readDesiredSettings() const;
    void publishDisconnected(RunState& state);
    void runCameraSession(CameraData& desired, std::stop_token stopToken,
                          ApriltagPoseEstimator& poseEstimator,
                          const ApriltagFieldLayout& fieldLayout, RunState& state);
    void processFrame(CalibratedCamera& calibratedCamera, CameraDetectionUpdate& update,
                      const ApriltagDetectorSettings& latestDetection,
                      ApriltagPoseEstimator& poseEstimator, const ApriltagFieldLayout& fieldLayout,
                      std::vector<ApriltagPoseEstimate>& tagPoses, nlohmann::json& robotPose,
                      nlohmann::json& rawRobotPose);
    nlohmann::json makeTargets(const CameraDetectionUpdate& update,
                               const std::vector<ApriltagPoseEstimate>& tagPoses,
                               const ApriltagDetectorSettings& latestDetection);

    nlohmann::json makeSnapshot(bool connected, int width, int height, double fps, double latencyMs,
                                uint64_t framesProcessed, const nlohmann::json& targets,
                                nlohmann::json robotPose = nullptr,
                                nlohmann::json rawRobotPose = nullptr) const;

    MJPEGWriter& stream;
    RobotPoseTracker& poseTracker;
    mutable std::mutex mutex;
    CameraData settings;
    std::jthread worker;
    nlohmann::json lastSnapshot;
    ApriltagFieldLayout fieldLayout;
    std::shared_ptr<ReplayRecorder> replayRecorder;
    std::shared_ptr<pipeline_profiling::Aggregate> profiling;
};
