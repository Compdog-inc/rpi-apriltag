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

using namespace std::string_literals;
using namespace units::time;

using namespace std;
using namespace cv;

constexpr int STREAM_WIDTH = 640;
constexpr int STREAM_HEIGHT = 480;
constexpr int STREAM_FRAMERATE = 30;

static RadioManager radioManager;

int main(int argc, char *argv[])
{
    cv::Mat noCameraFrame = cv::Mat(STREAM_HEIGHT, STREAM_WIDTH, CV_8UC3, cv::Scalar(0, 0, 0));
    cv::putText(noCameraFrame, "No camera detected", cv::Point(50, STREAM_HEIGHT / 2), cv::FONT_HERSHEY_SIMPLEX, 1.0, cv::Scalar(0, 0, 255), 2);

    std::jthread webServerThread([](std::stop_token stop_token)
                                 { 
            constexpr int port = 5800;
            std::filesystem::path root = executable_directory().parent_path() / "web";

            if(!std::filesystem::exists(root))
            {
                std::cerr << "Web root directory does not exist: " << root << std::endl;
                return;
            }

            AsyncFileStreamer asyncFileStreamer(root);

            uWS::App().get("/*", [&asyncFileStreamer](auto *res, auto *req)
                                                 {
                asyncFileStreamer.streamFile(res, req); })
                                        .listen(port, [port, root](auto *token)
                                                {
                if (token) {
                    std::cout << "Serving " << root << " over HTTP on " << port << std::endl;
                } }).run(); });

    MJPEGWriter stream(5801);
    stream.write(noCameraFrame);
    stream.start();
    std::cout << "MJPEG server started on port 5801" << std::endl;

    std::cout << "Enabling video capture" << std::endl;

    // Initialize camera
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
        cerr << "Couldn't open video capture device" << endl;
        return -1;
    }

    cameraInitTimer.stop();
    std::cout << "Camera initialized in "
              << std::fixed << std::setprecision(3) << cameraInitTimer.getTimeSec() << " seconds" << std::endl;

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

    stream.stop();

    return 0;
}