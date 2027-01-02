#include <algorithm>
#include <array>
#include <chrono>
#include <utility>

#include "control/ReplayRecorder.h"
#include "pipeline/CameraPipeline.h"

void CameraPipeline::runCameraSession(CameraData& desired, std::stop_token stopToken,
                                      ApriltagPoseEstimator& poseEstimator,
                                      const ApriltagFieldLayout& fieldLayout, RunState& state) {
    Camera camera(desired.cameraSettings);
    if (!camera.isOpened()) {
        stream.setDisconnected(desired.device.id, desired.device.name);
        publishDisconnected(state);
        return;
    }

    const int width = std::max<int>(1, camera.getWidth());
    const int height = std::max<int>(1, camera.getHeight());
    CalibratedCamera calibratedCamera(std::move(camera), desired.robotToCamera);
    for (const auto& calibration : desired.calibrations)
        if (calibration.width == width && calibration.height == height) {
            calibratedCamera.setCalibration(calibration);
            break;
        }
    calibratedCamera.setDetectorSettings(desired.detectionSettings);
    calibratedCamera.setTagIdFilter(desired.detectionSettings.tagFilterIds);
    {
        std::lock_guard lock(mutex);
        lastSnapshot =
            makeSnapshot(true, width, height, 0.0, 0.0, state.framesProcessed, state.targets);
    }

    unsigned int missedFrames = 0;
    while (!stopToken.stop_requested() && missedFrames < 3) {
        const auto loopStart = std::chrono::steady_clock::now();
        pipeline_profiling::Frame timing;
        CameraSettings latestCamera;
        ApriltagDetectorSettings latestDetection;
        std::unordered_set<CameraCalibration, CameraCalibrationHash> latestCalibrations;
        Transform3d latestRobotToCamera;
        {
            std::lock_guard lock(mutex);
            latestCamera = settings.cameraSettings;
            latestDetection = settings.detectionSettings;
            latestCalibrations = settings.calibrations;
            latestRobotToCamera = settings.robotToCamera;
        }

        const bool cameraChanged =
            latestCamera.device.path != desired.cameraSettings.device.path ||
            latestCamera.currentMode != desired.cameraSettings.currentMode ||
            latestCamera.autoExposure != desired.cameraSettings.autoExposure ||
            latestCamera.exposure != desired.cameraSettings.exposure ||
            latestCamera.brightness != desired.cameraSettings.brightness ||
            latestCamera.gain != desired.cameraSettings.gain ||
            latestCamera.contrast != desired.cameraSettings.contrast ||
            latestCamera.backlightCompensation != desired.cameraSettings.backlightCompensation;
        if (cameraChanged) {
            if (!calibratedCamera.setCameraSettings(latestCamera)) {
                ++missedFrames;
                continue;
            }
            desired.cameraSettings = latestCamera;
        }
        calibratedCamera.setCalibration(std::nullopt);
        for (const auto& calibration : latestCalibrations)
            if (calibration.width == calibratedCamera.getWidth() &&
                calibration.height == calibratedCamera.getHeight()) {
                calibratedCamera.setCalibration(calibration);
                break;
            }
        calibratedCamera.setRobotToCamera(latestRobotToCamera);
        latestDetection.enablePoseEstimation =
            latestDetection.enablePoseEstimation && calibratedCamera.hasCalibration();
        calibratedCamera.setDetectorSettings(latestDetection);
        calibratedCamera.setTagIdFilter(latestDetection.tagFilterIds);

        const auto started = std::chrono::steady_clock::now();
        auto update = calibratedCamera.waitForUpdate();
        const double latencyMs =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started)
                .count();
        if (!update.has_value()) {
            if (!stopToken.stop_requested()) {
                stream.setDisconnected(desired.device.id, desired.device.name);
                publishDisconnected(state);
            }
            return;
        }
        missedFrames = 0;
        timing.stages[pipeline_profiling::Capture] = update->captureMs;
        timing.stages[pipeline_profiling::Grab] = update->grabMs;
        timing.stages[pipeline_profiling::Detection] = update->detectionMs;

        std::vector<ApriltagPoseEstimate> tagPoses;
        state.robotPose = nullptr;
        state.rawRobotPose = nullptr;
        auto stageStart = std::chrono::steady_clock::now();
        processFrame(calibratedCamera, *update, latestDetection, poseEstimator, fieldLayout,
                     tagPoses, state.robotPose, state.rawRobotPose);
        auto stageEnd = std::chrono::steady_clock::now();
        timing.stages[pipeline_profiling::Pose] =
            pipeline_profiling::milliseconds(stageStart, stageEnd);
        cv::Mat streamFrame;
        const int captureFps = latestCamera.currentMode ? latestCamera.currentMode->framerate : 30;
        stageStart = stageEnd;
        const bool sendFrame = state.streamProcessor.process(
            update->bgrFrame, latestCamera, captureFps, update->captureTime, streamFrame);
        stageEnd = std::chrono::steady_clock::now();
        timing.stages[pipeline_profiling::Stream] =
            pipeline_profiling::milliseconds(stageStart, stageEnd);
        if (sendFrame) stream.write(desired.device.id, streamFrame);
        state.targets = makeTargets(*update, tagPoses, latestDetection);

        ++state.framesProcessed;
        ++state.fpsWindowFrames;

        const auto now = std::chrono::steady_clock::now();
        if (now - state.fpsWindowStart >= 1s) {
            state.fps = static_cast<double>(state.fpsWindowFrames) /
                        std::chrono::duration<double>(now - state.fpsWindowStart).count();
            state.fpsWindowFrames = 0;
            state.fpsWindowStart = now;
        }

        nlohmann::json cameraSnapshot;
        {
            std::lock_guard lock(mutex);
            if (fieldLayout.getName() != this->fieldLayout.getName()) break;
            lastSnapshot =
                makeSnapshot(true, calibratedCamera.getWidth(), calibratedCamera.getHeight(),
                             state.fps, latencyMs, state.framesProcessed, state.targets,
                             state.robotPose, state.rawRobotPose);
            cameraSnapshot = lastSnapshot;
        }
        stageStart = std::chrono::steady_clock::now();
        if (replayRecorder) {
            nlohmann::json field = {{"name", fieldLayout.getName()},
                                    {"tags", nlohmann::json::array()},
                                    {"tagSizeMeters", fieldLayout.getTagSize().to<double>()}};
            for (const auto& tag : fieldLayout.getAllTags())
                field["tags"].push_back({{"id", tag.id},
                                         {"discriminator", tag.discriminator},
                                         {"pose", camera_preferences::poseToJson(tag.pose)}});
            replayRecorder->frame(desired.device.id, update->bgrFrame,
                                  update->timestamp.to<double>(),
                                  {{"camera", std::move(cameraSnapshot)},
                                   {"fieldLayout", std::move(field)},
                                   {"targets", state.targets},
                                   {"robotPose", state.robotPose},
                                   {"rawRobotPose", state.rawRobotPose}});
        }
        stageEnd = std::chrono::steady_clock::now();
        timing.stages[pipeline_profiling::Replay] =
            pipeline_profiling::milliseconds(stageStart, stageEnd);
        const auto loopEnd = std::chrono::steady_clock::now();
        timing.total = pipeline_profiling::milliseconds(loopStart, loopEnd);
        for (size_t i = 0; i < pipeline_profiling::Other; ++i)
            if (i != pipeline_profiling::Server)
                timing.stages[pipeline_profiling::Other] += timing.stages[i];
        timing.stages[pipeline_profiling::Other] =
            std::max(0.0, timing.total - timing.stages[pipeline_profiling::Other]);
        if (profiling) profiling->add(timing);
    }

    if (!stopToken.stop_requested()) {
        {
            std::lock_guard lock(mutex);
            if (fieldLayout.getName() != this->fieldLayout.getName()) return;
        }
        stream.setDisconnected(desired.device.id, desired.device.name);
        publishDisconnected(state);
    }
}
