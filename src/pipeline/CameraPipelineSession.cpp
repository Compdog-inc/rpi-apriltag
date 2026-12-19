#include "pipeline/CameraPipeline.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <utility>

void CameraPipeline::runCameraSession(
    DesiredSettings &desired,
    std::stop_token stopToken,
    ApriltagPoseEstimator &poseEstimator,
    const ApriltagFieldLayout &fieldLayout,
    RunState &state)
{
    Camera camera(desired.camera);
    if (!camera.isOpened())
    {
        stream.setDisconnected(id, desired.camera.device.name);
        publishDisconnected(state);
        return;
    }

    const int width = std::max<int>(1, camera.getWidth());
    const int height = std::max<int>(1, camera.getHeight());
    CalibratedCamera calibratedCamera(std::move(camera), desired.robotToCamera);
    calibratedCamera.setCalibration(desired.calibration, width, height);
    calibratedCamera.setDetectorSettings(desired.detection);
    calibratedCamera.setTagIdFilter(std::move(desired.tagIds));
    {
        std::lock_guard lock(mutex);
        lastSnapshot = makeSnapshot(true, width, height, 0.0, 0.0,
                                    state.framesProcessed, state.targets);
    }

    unsigned int missedFrames = 0;
    while (!stopToken.stop_requested() && missedFrames < 3)
    {
        CameraSettings latestCamera;
        ApriltagDetectorSettings latestDetection;
        std::unordered_set<uint8_t> latestTagIds;
        std::optional<CameraCalibration> latestCalibration;
        StreamSettings latestStream;
        Transform3d latestRobotToCamera;
        {
            std::lock_guard lock(mutex);
            latestCamera = cameraSettings;
            latestDetection = detectionSettings;
            latestTagIds = tagIds;
            latestCalibration = calibration;
            latestStream = streamSettings;
            latestRobotToCamera = robotToCamera;
        }

        const bool cameraChanged =
            latestCamera.device.path != desired.camera.device.path ||
            latestCamera.modeIndex != desired.camera.modeIndex ||
            latestCamera.autoExposure != desired.camera.autoExposure ||
            latestCamera.exposure != desired.camera.exposure ||
            latestCamera.brightness != desired.camera.brightness ||
            latestCamera.gain != desired.camera.gain ||
            latestCamera.backlightCompensation != desired.camera.backlightCompensation;
        if (cameraChanged)
        {
            if (!calibratedCamera.setCameraSettings(latestCamera))
            {
                ++missedFrames;
                continue;
            }
            desired.camera = latestCamera;
        }
        calibratedCamera.setCalibration(latestCalibration, calibratedCamera.getWidth(), calibratedCamera.getHeight());
        calibratedCamera.setRobotToCamera(latestRobotToCamera);
        latestDetection.poseEstimation = latestDetection.poseEstimation && calibratedCamera.hasCalibration();
        calibratedCamera.setDetectorSettings(latestDetection);
        calibratedCamera.setTagIdFilter(std::move(latestTagIds));

        const auto started = std::chrono::steady_clock::now();
        auto update = calibratedCamera.waitForUpdate();
        const double latencyMs = std::chrono::duration<double, std::milli>(
                                     std::chrono::steady_clock::now() - started)
                                     .count();
        if (!update.has_value())
        {
            if (!stopToken.stop_requested())
            {
                stream.setDisconnected(id, desired.camera.device.name);
                publishDisconnected(state);
            }
            return;
        }
        missedFrames = 0;

        std::vector<ApriltagPoseEstimate> tagPoses;
        state.robotPose = nullptr;
        state.rawRobotPose = nullptr;
        processFrame(calibratedCamera, *update, latestDetection, poseEstimator,
                     fieldLayout, tagPoses, state.robotPose, state.rawRobotPose);
        cv::Mat streamFrame;
        const int captureFps = latestCamera.getMode().framerate;
        if (state.streamProcessor.process(update->bgrFrame, latestStream, captureFps,
                                          update->captureTime, streamFrame))
            stream.write(id, streamFrame);
        state.targets = makeTargets(*update, tagPoses, latestDetection);

        ++state.framesProcessed;
        ++state.fpsWindowFrames;

        const auto now = std::chrono::steady_clock::now();
        if (now - state.fpsWindowStart >= 1s)
        {
            state.fps = static_cast<double>(state.fpsWindowFrames) /
                        std::chrono::duration<double>(now - state.fpsWindowStart).count();
            state.fpsWindowFrames = 0;
            state.fpsWindowStart = now;
        }

        std::lock_guard lock(mutex);
        lastSnapshot = makeSnapshot(true, calibratedCamera.getWidth(),
                                    calibratedCamera.getHeight(), state.fps,
                                    latencyMs, state.framesProcessed,
                                    state.targets, state.robotPose, state.rawRobotPose);
    }

    if (!stopToken.stop_requested())
    {
        stream.setDisconnected(id, desired.camera.device.name);
        publishDisconnected(state);
    }
}

