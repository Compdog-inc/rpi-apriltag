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

using namespace std::string_literals;
using namespace units::time;

using namespace std;
using namespace cv;

constexpr int STREAM_WIDTH = 640;
constexpr int STREAM_HEIGHT = 480;
constexpr int STREAM_FRAMERATE = 30;

static void draw2DTagOutlines(CameraDetectionUpdate &update)
{
    // Draw detection outlines
    for (auto &obj : update.objects)
    {
        if (obj.type != CameraDetectionType::Apriltag)
            continue;

        cv::line(update.bgrFrame, cv::Point(obj.corners[3].first, obj.corners[3].second),
                 cv::Point(obj.corners[2].first, obj.corners[2].second),
                 cv::Scalar(0, 0xff, 0), 2);
        cv::line(update.bgrFrame, cv::Point(obj.corners[3].first, obj.corners[3].second),
                 cv::Point(obj.corners[0].first, obj.corners[0].second),
                 cv::Scalar(0, 0, 0xff), 2);
        cv::line(update.bgrFrame, cv::Point(obj.corners[2].first, obj.corners[2].second),
                 cv::Point(obj.corners[1].first, obj.corners[1].second),
                 cv::Scalar(0xff, 0, 0), 2);
        cv::line(update.bgrFrame, cv::Point(obj.corners[1].first, obj.corners[1].second),
                 cv::Point(obj.corners[0].first, obj.corners[0].second),
                 cv::Scalar(0xff, 0, 0), 2);

        std::stringstream ss;
        ss << (int)obj.id;
        std::string text = ss.str();
        auto fontface = cv::FONT_HERSHEY_SCRIPT_SIMPLEX;
        double fontscale = 1.2;
        int baseline;
        cv::Size textsize = cv::getTextSize(text, fontface, fontscale, 2,
                                            &baseline);
        cv::putText(update.bgrFrame, text, cv::Point(obj.corners[0].first - textsize.width / 2, obj.corners[0].second + textsize.height / 2),
                    fontface, fontscale, cv::Scalar(0xff, 0x99, 0), 2);
    }
}

static void draw3DTagOutlines(const CalibratedCamera &camera, CameraDetectionUpdate &update, const std::vector<ApriltagPoseEstimate> &tags, std::array<cv::Point3f, 4> tagCorners)
{
    constexpr double tagDepth = 0.018; // 18 mm
    constexpr double tagAxisLength = tagDepth;

    std::vector<cv::Point3f>
        tagCorners3D = {
            tagCorners[0],
            tagCorners[1],
            tagCorners[2],
            tagCorners[3],
            cv::Point3f(tagCorners[0].x, tagCorners[0].y, tagDepth),
            cv::Point3f(tagCorners[1].x, tagCorners[1].y, tagDepth),
            cv::Point3f(tagCorners[2].x, tagCorners[2].y, tagDepth),
            cv::Point3f(tagCorners[3].x, tagCorners[3].y, tagDepth),
    };

    std::vector<cv::Point3f> tagAxis3D = {
        cv::Point3f(0, 0, 0),
        cv::Point3f(-tagAxisLength, 0, 0),
        cv::Point3f(0, -tagAxisLength, 0),
        cv::Point3f(0, 0, tagAxisLength),
    };

    for (const auto &tag : tags)
    {
        std::vector<cv::Point2f> projectedCorners;

        Transform3d tagPose = convertNWUToEDN(tag.poseBest);

        Eigen::Vector3d rvec = tagPose.getRotation().toVector();
        Eigen::Vector3d tvec = Eigen::Vector3d(tagPose.getTranslation().getX().to<double>(), tagPose.getTranslation().getY().to<double>(), tagPose.getTranslation().getZ().to<double>());

        cv::Mat rvecMat(3, 1, CV_64F, rvec.data());
        cv::Mat tvecMat(3, 1, CV_64F, tvec.data());

        cv::projectPoints(tagCorners3D, rvecMat, tvecMat, camera.getCameraMatrix(), camera.getDistortionCoeffs(), projectedCorners);

        // Draw axis
        std::vector<cv::Point2f> projectedAxis;
        cv::projectPoints(tagAxis3D, rvecMat, tvecMat, camera.getCameraMatrix(), camera.getDistortionCoeffs(), projectedAxis);
        cv::line(update.bgrFrame, projectedAxis[0], projectedAxis[1], cv::Scalar(0, 255, 0), 2); // X-axis in green (actually y)
        cv::line(update.bgrFrame, projectedAxis[0], projectedAxis[2], cv::Scalar(255, 0, 0), 2); // Y-axis in blue (actually z)
        cv::line(update.bgrFrame, projectedAxis[0], projectedAxis[3], cv::Scalar(0, 0, 255), 2); // Z-axis in red (actually x)

        // Draw the projected cube edges

        // Green bottom square
        for (int i = 0; i < 4; i++)
        {
            cv::line(update.bgrFrame, projectedCorners[i], projectedCorners[(i + 1) % 4], cv::Scalar(0, 255, 0), 2);
        }

        // Blue vertical edges
        for (int i = 0; i < 4; i++)
        {
            cv::line(update.bgrFrame, projectedCorners[i], projectedCorners[i + 4], cv::Scalar(255, 0, 0), 2);
        }

        // Draw 2D corner circles
        for (const auto &corner : update.objects[tag.cameraObjectIndex].corners)
        {
            cv::circle(update.bgrFrame, cv::Point(corner.first, corner.second), 2, cv::Scalar(0, 0, 255), -1);
        }

        // Yellow top square
        for (int i = 4; i < 8; i++)
        {
            cv::line(update.bgrFrame, projectedCorners[i], projectedCorners[(i + 1) % 4 + 4], cv::Scalar(0, 255, 255), 2);
        }
    }
}

int main(int argc, char *argv[])
{
    cv::Mat noCameraFrame = cv::Mat(STREAM_HEIGHT, STREAM_WIDTH, CV_8UC3, cv::Scalar(0, 0, 0));
    cv::putText(noCameraFrame, "No camera detected", cv::Point(50, STREAM_HEIGHT / 2), cv::FONT_HERSHEY_SIMPLEX, 1.0, cv::Scalar(0, 0, 255), 2);

    std::thread webServerThread([]()
                                { 
            constexpr int port = 5800;
            std::string root = "E:/GitHub/rpi-apriltag/web";

            AsyncFileStreamer asyncFileStreamer(root);

            uWS::App().get("/*", [&asyncFileStreamer](auto *res, auto *req)
                                                 {
                asyncFileStreamer.streamFile(res, req); })
                                        .listen(port, [port, root](auto *token)
                                                {
                if (token) {
                    std::cout << "Serving " << root << " over HTTP a " << port << std::endl;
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

                draw3DTagOutlines(calibratedCamera, *update, tags, apriltagPoseEstimator.getFieldLayout().getLocalTagCorners());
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

    webServerThread.join();

    return 0;
}