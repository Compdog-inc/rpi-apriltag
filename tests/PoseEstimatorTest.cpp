#include "apriltag/ApriltagPoseEstimator.h"
#include "pipeline/PoseKalmanFilter.h"
#include "pipeline/PoseMeasurementNoise.h"
#include "pipeline/RobotPoseTracker.h"

#include <cmath>
#include <numbers>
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
int16_t CalibratedCamera::getWidth() const { return 640; }
int16_t CalibratedCamera::getHeight() const { return 480; }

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

bool testKalmanFilter()
{
    using namespace std::chrono_literals;
    const PoseKalmanFilter::TimePoint start{10s};
    PoseKalmanFilter filter;
    const PoseKalmanFilter::StandardDeviations noise{0.1, 0.1, 0.1, 0.1, 0.1, 0.1};
    const auto pose = [](double x, double yaw)
    {
        return Pose3d(meter_t(x), 0_m, 0_m, Rotation3d(0_rad, 0_rad, radian_t(yaw)));
    };
    if (!filter.update(start, pose(0.0, 3.13), noise) ||
        !filter.update(start + 100ms, pose(0.1, -3.13), noise))
        return false;
    const auto filtered = filter.poseAt(start + 100ms);
    if (!filtered || filtered->getX().value() <= 0.0 || filtered->getX().value() >= 0.1 ||
        std::abs(std::atan2(filtered->getRotation().getQuaternion().toRotationMatrix()(1, 0),
                            filtered->getRotation().getQuaternion().toRotationMatrix()(0, 0))) < 3.0)
        return false;
    if (filter.update(start + 200ms, pose(20.0, 0.0), noise))
        return false;
    if (!filter.update(start + 50ms, pose(0.05, 3.14), noise) ||
        filter.lastMeasurementTime() != start + 100ms)
        return false;
    const auto interpolated = filter.poseAt(start + 75ms);
    if (!interpolated || !std::isfinite(interpolated->getX().value()) ||
        std::abs(interpolated->getRotation().getQuaternion().toRotationMatrix()(0, 0) + 1.0) > 0.01)
        return false;
    if (std::abs(filter.poseAt(start + 100ms)->getX().value()) >= 0.2)
        return false;

    PoseKalmanFilter precise, uncertain;
    const PoseKalmanFilter::StandardDeviations largeNoise{0.5, 0.5, 0.5, 0.5, 0.5, 0.5};
    if (!precise.update(start, pose(0.0, 0.0), noise) ||
        !uncertain.update(start, pose(0.0, 0.0), noise) ||
        !precise.update(start + 100ms, pose(0.1, 0.0), noise) ||
        !uncertain.update(start + 100ms, pose(0.1, 0.0), largeNoise))
        return false;
    return precise.poseAt(start + 100ms)->getX().value() >
           uncertain.poseAt(start + 100ms)->getX().value();
}

bool testSharedTracker(CalibratedCamera &camera)
{
    using namespace std::chrono_literals;
    const Pose3d fieldA(1_m, 0_m, 0_m, Rotation3d());
    const Pose3d fieldB(1_m, 1_m, 0_m, Rotation3d(0_deg, 0_deg, 180_deg));
    const ApriltagFieldLayout layout({{2, 1, fieldA}, {2, 2, fieldB}}, 0.1_m);
    ApriltagPoseEstimator estimator(layout);
    RobotPoseTracker tracker;
    ApriltagDetectorSettings settings{};
    settings.alwaysUseSingleTagPoseEstimation = true;
    settings.singleTagPoseAlgorithm = "closestToFloor";
    CameraDetectionUpdate update{};
    update.objects.resize(1);
    update.objects[0].id = 2;
    update.objects[0].type = CameraDetectionType::Apriltag;
    const auto start = PoseKalmanFilter::TimePoint{10s};
    const Transform3d original(Translation3d(1_m, 0_m, 0_m), Rotation3d());
    const Transform3d alternate(Translation3d(0.8_m, 0_m, 0_m), Rotation3d());
    update.captureTime = start;
    std::vector<ApriltagPoseEstimate> first{{2, original, 1.0, alternate, 1.01, 0}};
    const auto initial = tracker.update("first", camera, update, first, settings, estimator);
    if (!initial.raw || !initial.filtered || first[0].discriminator != 1)
        return false;

    update.captureTime = start + 100ms;
    std::vector<ApriltagPoseEstimate> reversed{{2, alternate, 0.99, original, 1.0, 0}};
    const auto stable = tracker.update("first", camera, update, reversed, settings, estimator);
    if (!stable.raw || !stable.filtered || reversed[0].discriminator != 1 ||
        std::abs(reversed[0].poseBest.getX().value() - 1.0) > 1e-6)
        return false;

    update.captureTime = start + 50ms;
    const Transform3d secondCameraTag(Pose3d(0.1_m, 0_m, 0_m, Rotation3d()), fieldB);
    std::vector<ApriltagPoseEstimate> second{{2, secondCameraTag, 0.5, Transform3d(), -1.0, 0}};
    const auto shared = tracker.update("second", camera, update, second, settings, estimator);
    if (!shared.raw || !shared.filtered || second[0].discriminator != 2 ||
        shared.sourceCameraId != "first" ||
        shared.filtered->pose.getX().value() <= 0.005 ||
        shared.filtered->pose.getX().value() >= 0.2)
        return false;

    update.captureTime = start + 200ms;
    update.objects.push_back(CameraDetectionObject{});
    update.objects[1].id = 9;
    settings.singleTagPoseAlgorithm = "lowestAmbiguity";
    std::vector<ApriltagPoseEstimate> withUnknown{
        {9, original, 0.1, Transform3d(), -1.0, 1},
        {2, original, 1.0, Transform3d(), -1.0, 0},
    };
    const auto known = tracker.update("first", camera, update, withUnknown, settings, estimator);
    if (!known.raw || known.raw->usedTags.size() != 1 ||
        known.raw->usedTags[0].detection.id != 2 ||
        std::abs(withUnknown[1].poseBest.getX().value() - 1.0) >= 1e-6)
        return false;
    update.captureTime = start + 300ms;
    std::vector<ApriltagPoseEstimate> clearAlternative{{2, alternate, 0.01, original, 1e6, 0}};
    tracker.update("first", camera, update, clearAlternative, settings, estimator);
    if (std::abs(clearAlternative[0].poseBest.getX().value() - 0.8) >= 1e-6)
        return false;

    update.captureTime = start + 400ms;
    update.objects[1].id = 2;
    const Transform3d fieldBFromOrigin(Pose3d(), fieldB);
    std::vector<ApriltagPoseEstimate> simultaneous{
        {2, original, 0.2, Transform3d(), -1.0, 0},
        {2, fieldBFromOrigin, 0.2, Transform3d(), -1.0, 1},
    };
    const auto both = tracker.update("first", camera, update, simultaneous, settings, estimator);
    if (!both.raw || simultaneous[0].discriminator != 1 || simultaneous[1].discriminator != 2)
        return false;
    update.captureTime = start + 500ms;
    std::vector<ApriltagPoseEstimate> competing{
        {2, original, 0.2, Transform3d(), -1.0, 0},
        {2, original, 0.2, Transform3d(), -1.0, 1},
    };
    tracker.update("first", camera, update, competing, settings, estimator);
    if (competing[0].discriminator == 0 || competing[1].discriminator == 0 ||
        competing[0].discriminator == competing[1].discriminator)
        return false;
    update.captureTime = start + 2s;
    std::vector<ApriltagPoseEstimate> none;
    const auto lost = tracker.update("first", camera, update, none, settings, estimator);
    if (lost.raw || lost.filtered)
        return false;
    update.captureTime = start + 2100ms;
    std::vector<ApriltagPoseEstimate> reacquired{{2, original, 0.2, Transform3d(), -1.0, 0}};
    const auto recovered = tracker.update("first", camera, update, reacquired, settings, estimator);
    return recovered.raw && recovered.filtered;
}

bool testMeasurementNoise(const CalibratedCamera &camera)
{
    CameraDetectionObject detection{};
    detection.id = 2;
    detection.area = 0.04;
    EstimatedRobotPose estimate{
        .pose = Pose3d(), .timestamp = 0_s, .usedTags = {{detection, 1}},
        .averageTagDistance = 1_m,
    };
    std::vector<ApriltagPoseEstimate> tags{{2, Transform3d(), 0.5, Transform3d(), -1.0, 0}};
    tags[0].discriminator = 1;
    const auto close = estimatePoseMeasurementNoise(estimate, tags, camera);
    estimate.averageTagDistance = 3_m;
    const auto distant = estimatePoseMeasurementNoise(estimate, tags, camera);
    estimate.averageTagDistance = 1_m;
    estimate.usedTags[0].detection.area = 0.0001;
    const auto small = estimatePoseMeasurementNoise(estimate, tags, camera);
    return distant[0] > close[0] && distant[5] > close[5] &&
           small[0] > close[0] && small[5] > close[5];
}

int main()
{
    ApriltagFieldLayout layout({
        {2, 1, Pose3d(1_m, 0_m, 0.4_m, Rotation3d())},
        {2, 2, Pose3d(1_m, 0.5_m, 0.8_m, Rotation3d())},
    }, 0.1_m);
    Camera camera(CameraSettings{});
    CalibratedCamera calibrated(std::move(camera), Transform3d(), Eigen::Matrix3d::Identity(), {});
    if (!testKalmanFilter() || !testSharedTracker(calibrated) || !testMeasurementNoise(calibrated))
    {
        std::cerr << "Shared pose tracking failed\n";
        return 1;
    }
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

    if (!hasTags(estimator.estimateLowestAmbiguity(calibrated, update, poses), {{2, 2}}) ||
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
