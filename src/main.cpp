#include <iostream>
#include <iomanip>

#include <opencv2/opencv.hpp>

#include "device/platform.h"
#include "device/camera.h"

#include "mjpeg/MJPEGWriter.h"

#include <App.h>
#include "aio/AsyncFileStreamer.h"

#include <string>

#include "vision/CalibratedCamera.h"
#include "apriltag/ApriltagPoseEstimator.h"

#include "math/util/MathUtils.h"
#include "stream/StreamDecorator.h"

#include "radio/RadioManager.h"

#include "device/utils.h"

#include "logger.h"

using namespace std::string_literals;
using namespace units::time;

using namespace std;
using namespace cv;

constexpr int STREAM_WIDTH = 640;
constexpr int STREAM_HEIGHT = 480;
constexpr int STREAM_FRAMERATE = 30;

int main(int argc, char *argv[])
{
    (void)argc;
    (void)argv;

    Logger::init();

    RadioManager radioManager;

    auto logger = Logger::get("Main");

    logger->info("Creating no camera frame");
    cv::Mat noCameraFrame = cv::Mat(STREAM_HEIGHT, STREAM_WIDTH, CV_8UC3, cv::Scalar(0, 0, 0));
    cv::putText(noCameraFrame, "No camera detected", cv::Point(50, STREAM_HEIGHT / 2), cv::FONT_HERSHEY_SIMPLEX, 1.0, cv::Scalar(0, 0, 255), 2);

    logger->info("Starting web server thread");
    std::jthread webServerThread([](std::stop_token)
                                 { 
            auto logger = Logger::get("WebServer");
            logger->info("Starting web server");

            constexpr int port = 5800;
            std::filesystem::path root = executable_directory().parent_path() / "web";

            if(!std::filesystem::exists(root))
            {
                logger->error("Web root directory does not exist: {}", root.string());
                return;
            }

            AsyncFileStreamer asyncFileStreamer(root);

            uWS::App().get("/*", [&asyncFileStreamer, logger](auto *res, auto *req)
                                                 {
                logger->trace("Serving file: {}", req->getUrl());
                asyncFileStreamer.streamFile(res, req); })
                                        .listen(port, [port, root, logger](auto *token)
                                                {
                if (token) {
                    logger->info("Serving {} over HTTP on {}", root.string(), port);
                } }).run(); });

    logger->info("Starting MJPEG stream");
    MJPEGWriter stream(5801);
    logger->trace("Writing no camera frame to stream");
    stream.write(noCameraFrame);
    stream.start();
    logger->info("MJPEG server started on port 5801");

    logger->info("Enabling video capture");

    // Initialize camera
    logger->info("Initializing camera");
    cv::TickMeter cameraInitTimer;
    cameraInitTimer.start();
    Camera camera({
        .device = platform::getAvailableCameras()[0],
        .modeIndex = 0,
        .autoExposure = false,
        .exposure = -9,
        .backlightCompensation = BacklightCompensation::HIGH,
        .brightness = 0,
        .gain = 30,
    });

    if (!camera.isOpened())
    {
        logger->error("Couldn't open video capture device");
        return -1;
    }

    cameraInitTimer.stop();
    logger->info("Camera initialized in {:.3f} seconds", cameraInitTimer.getTimeSec());

    logger->info("Creating calibrated camera");
    CalibratedCamera calibratedCamera(std::move(camera), Transform3d(), CalibratedCamera::createCameraMatrix(561.4052054242001, 548.4542019098574, 323.7463087237387, 238.28719811647105), {
                                                                                                                                                                                               0.03691846735427928,
                                                                                                                                                                                               -0.006713373793684708,
                                                                                                                                                                                               0.0009452231539555336,
                                                                                                                                                                                               -0.000627457819897576,
                                                                                                                                                                                               -0.08803908015534953,
                                                                                                                                                                                               -0.0014740327072223832,
                                                                                                                                                                                               0.0005261688465554348,
                                                                                                                                                                                               0.003619643592488205,
                                                                                                                                                                                           });
    calibratedCamera.setTagIdFilter({0, 1, 2, 3, 4});

    logger->info("Creating apriltag pose estimator");
    ApriltagPoseEstimator apriltagPoseEstimator =
        ApriltagPoseEstimator(ApriltagFieldLayout::create2027OverrideFieldLayout());

    auto startTime = std::chrono::high_resolution_clock::now();
    while (true)
    {
        auto update = calibratedCamera.waitForUpdate();

        auto currentTime = std::chrono::high_resolution_clock::now();
        std::chrono::duration<double> elapsed = currentTime - startTime;

        apriltagPoseEstimator.updateRobotOrientation(second_t(std::chrono::duration_cast<std::chrono::duration<double>>(currentTime.time_since_epoch()).count()), Rotation2d());

        if (elapsed > std::chrono::duration<double>(1.0 / STREAM_FRAMERATE))
        {
            startTime = currentTime;
            if (update.has_value())
            {
                std::vector<ApriltagPoseEstimate> tags =
                    apriltagPoseEstimator.estimateTagPoses(calibratedCamera, update.value());

                Pose2d poseAtUpdate = Pose2d();

                bool matchedTags = apriltagPoseEstimator.tryAssignTagDiscriminators(
                    tags, calibratedCamera, update.value(), poseAtUpdate);

                if (matchedTags)
                {
                    // If aligning to scoring element this is most accurate
                    std::optional<EstimatedRobotPose> estimatedPose =
                        apriltagPoseEstimator.estimateDistanceTrigSolve(calibratedCamera, update.value(), tags);
                    if (estimatedPose.has_value())
                    {
                    }
                }

                // StreamDecorator::draw2DTagOutlines(*update);
                StreamDecorator::draw3DTagOutlines(*update, calibratedCamera, tags, apriltagPoseEstimator.getFieldLayout().getLocalTagCorners());
                auto bgr = update->bgrFrame;
                stream.write(bgr);
            }
            else
            {
                stream.write(noCameraFrame);
            }
        }
    }

    logger->info("Stopping MJPEG stream");
    stream.stop();

    return 0;
}