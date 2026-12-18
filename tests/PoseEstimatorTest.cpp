#include "apriltag/ApriltagPoseEstimator.h"

#include <iostream>

// These test-only constructors supply calibration without opening a physical camera.
namespace Logger
{
    std::shared_ptr<spdlog::logger> get(const std::string &) { return nullptr; }
}

Camera::Camera(const CameraSettings &settings) : settings(settings), width(0), height(0) {}
CalibratedCamera::CalibratedCamera(Camera &&camera, Transform3d transform,
                                   Eigen::Matrix3d, std::array<double, 8>)
    : camera(std::move(camera)), robotToCamera(transform),
      cameraMatrix(cv::Mat::eye(3, 3, CV_64F)),
      distortionCoeffs(cv::Mat::zeros(1, 8, CV_64F))
{
    cameraMatrix.at<double>(0, 0) = 500;
    cameraMatrix.at<double>(1, 1) = 500;
    cameraMatrix.at<double>(0, 2) = 320;
    cameraMatrix.at<double>(1, 2) = 240;
}
CalibratedCamera::~CalibratedCamera() = default;

bool hasTags(const std::optional<EstimatedRobotPose> &pose,
             std::initializer_list<std::pair<uint8_t, uint8_t>> expected)
{
    if (!pose || pose->usedTags.size() != expected.size())
        return false;
    size_t i = 0;
    for (const auto &[id, discriminator] : expected)
    {
        const auto &tag = pose->usedTags[i++];
        if (tag.detection.id != id || tag.discriminator != discriminator)
            return false;
    }
    return true;
}

int main()
{
    ApriltagFieldLayout layout({
        {2, 1, Pose3d(1_m, 0_m, 0.4_m, Rotation3d())},
        {2, 2, Pose3d(1_m, 0.5_m, 0.8_m, Rotation3d())},
    }, 0.1_m);
    Camera camera(CameraSettings{});
    CalibratedCamera calibrated(std::move(camera), Transform3d(), Eigen::Matrix3d::Identity(), {});
    ApriltagPoseEstimator estimator(layout);
    CameraDetectionUpdate update{};
    update.objects.resize(5);
    update.objects[0].type = CameraDetectionType::ColorBlob;
    update.objects[1].id = 2;
    update.objects[2].id = 2;
    update.objects[3].id = 9;
    update.objects[4].id = 2;

    for (size_t i = 1; i <= 2; ++i)
    {
        const auto corners = layout.getFieldTagCorners(2, static_cast<uint8_t>(i)).value();
        std::vector<cv::Point3f> objectPoints(corners.begin(), corners.end());
        std::vector<cv::Point2f> imagePoints;
        cv::projectPoints(objectPoints, cv::Vec3d(0.1, 0.2, 0.0), cv::Vec3d(0, 0, 5),
                          calibrated.getCameraMatrix(), calibrated.getDistortionCoeffs(), imagePoints);
        for (size_t corner = 0; corner < 4; ++corner)
        {
            const auto &point = imagePoints[(corner + 2) % 4];
            update.objects[i].corners[corner] = {point.x, point.y};
        }
    }

    const Transform3d farPose(Translation3d(1_m, 0_m, 0.4_m), Rotation3d());
    const Transform3d nearPose(Translation3d(0.5_m, 0_m, 0.8_m), Rotation3d());
    std::vector<ApriltagPoseEstimate> poses{
        {2, farPose, 1, farPose, 2, 1},
        {2, nearPose, 1, nearPose, 3, 2},
        {9, farPose, 1, farPose, 2, 3},
    };
    poses[0].discriminator = 1;
    poses[1].discriminator = 2;
    poses[2].discriminator = 1;

    if (!hasTags(estimator.estimateLowestAmbiguity(calibrated, update, poses), {{2, 1}}) ||
        !hasTags(estimator.estimateClosestToPose(calibrated, update, {poses[1]}, Pose2d()), {{2, 2}}) ||
        !hasTags(estimator.estimateAveragePose(calibrated, update, poses), {{2, 1}, {2, 2}}) ||
        !hasTags(estimator.estimatePnp(calibrated, update, poses), {{2, 1}, {2, 2}}))
    {
        std::cerr << "Estimator did not report precisely the tags used in its solution\n";
        return 1;
    }
    estimator.updateRobotOrientation(update.timestamp, Rotation2d());
    if (!hasTags(estimator.estimateDistanceTrigSolve(calibrated, update, poses), {{2, 2}}))
    {
        std::cerr << "Distance solve reported the wrong detection\n";
        return 1;
    }
    poses[1].discriminator = 0;
    if (!hasTags(estimator.estimateClosestToFloor(calibrated, update, {poses[1]}), {{2, 2}}))
    {
        std::cerr << "Floor solve did not report its selected field discriminator\n";
        return 1;
    }
}
