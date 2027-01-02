#include "pipeline/PoseMeasurementNoise.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>

#include "math/util/MathUtils.h"
#include "pipeline/PoseMath.h"
#include "pipeline/PoseNoiseLimits.h"

namespace {
    bool project(const pose_math::Components& values, const CalibratedCamera& camera,
                 const std::vector<cv::Point3d>& points, std::vector<cv::Point2d>& image) {
        const Pose3d cameraPose = pose_math::pose(values).wpilibPlus(camera.getRobotToCamera());
        const Transform3d worldToCamera = convertNWUToEDN(Transform3d(cameraPose, Pose3d()));
        const Eigen::Vector3d rotation = worldToCamera.getRotation().toVector();
        const Eigen::Vector3d translation = worldToCamera.getTranslation().getVector();
        const Eigen::Matrix3d matrix =
            worldToCamera.getRotation().getQuaternion().toRotationMatrix();
        for (const auto& point : points) {
            const Eigen::Vector3d local =
                matrix * Eigen::Vector3d(point.x, point.y, point.z) + translation;
            if (!local.allFinite() || local.z() <= 1e-6) return false;
        }
        cv::projectPoints(points, cv::Vec3d(rotation.x(), rotation.y(), rotation.z()),
                          cv::Vec3d(translation.x(), translation.y(), translation.z()),
                          camera.getCameraMatrix(), camera.getDistortionCoeffs(), image);
        return std::all_of(image.begin(), image.end(), [](const cv::Point2d& point) {
            return std::isfinite(point.x) && std::isfinite(point.y);
        });
    }

    std::optional<cv::Mat> geometryCovariance(const pose_math::Components& values,
                                              const CalibratedCamera& camera,
                                              const std::vector<cv::Point3d>& points,
                                              const std::vector<cv::Point2d>& observed) {
        std::vector<cv::Point2d> projected;
        if (!project(values, camera, points, projected)) return std::nullopt;
        double squaredError = 0.0;
        for (size_t i = 0; i < points.size(); ++i) {
            const cv::Point2d residual = observed[i] - projected[i];
            squaredError += residual.dot(residual);
        }

        cv::Mat jacobian(static_cast<int>(2 * points.size()), 6, CV_64F);
        constexpr double step = 1e-5;
        for (size_t axis = 0; axis < 6; ++axis) {
            auto plus = values, minus = values;
            plus[axis] += step;
            minus[axis] -= step;
            std::vector<cv::Point2d> upper, lower;
            if (!project(plus, camera, points, upper) || !project(minus, camera, points, lower))
                return std::nullopt;
            for (size_t i = 0; i < points.size(); ++i) {
                jacobian.at<double>(static_cast<int>(2 * i), static_cast<int>(axis)) =
                    (upper[i].x - lower[i].x) / (2 * step);
                jacobian.at<double>(static_cast<int>(2 * i + 1), static_cast<int>(axis)) =
                    (upper[i].y - lower[i].y) / (2 * step);
            }
        }
        cv::Mat singularValues, left, right;
        cv::SVD::compute(jacobian, singularValues, left, right);
        if (singularValues.total() < 6 ||
            singularValues.at<double>(5) <= singularValues.at<double>(0) * 1e-10)
            return std::nullopt;
        cv::Mat inverseVariance = cv::Mat::zeros(6, 6, CV_64F);
        for (int i = 0; i < 6; ++i)
            inverseVariance.at<double>(i, i) = 1.0 / std::pow(singularValues.at<double>(i), 2);
        const double pixelVariance = squaredError / static_cast<double>(2 * points.size() - 6);
        return pixelVariance * right.t() * inverseVariance * right;
    }

    cv::Mat fallbackCovariance(const EstimatedRobotPose& estimate,
                               const ApriltagFieldLayout& layout) {
        double distance = estimate.averageTagDistance.value();
        if (!std::isfinite(distance) || distance <= 0.0) distance = 1.0;
        double edge = 0.0;
        size_t edgeCount = 0;
        for (const auto& tag : estimate.usedTags) {
            for (size_t i = 0; i < 4; ++i) {
                const auto& [x, y] = tag.detection.corners[i];
                const auto& [nextX, nextY] = tag.detection.corners[(i + 1) % 4];
                edge += std::hypot(nextX - x, nextY - y);
                ++edgeCount;
            }
        }
        const double tagSize = layout.getTagSize().value();
        const double pixelScale = edgeCount && edge > 0.0 && tagSize > 0.0
                                      ? tagSize / (edge / edgeCount)
                                      : distance * 0.05;
        const double countScale = 1.0 / std::sqrt(static_cast<double>(estimate.usedTags.size()));
        const double position = std::max({0.02, distance * 0.015, pixelScale * 0.75}) * countScale;
        const double orientation =
            std::max({0.035, distance * 0.015, pixelScale * 2.0 / std::max(tagSize, 0.01)}) *
            countScale;
        cv::Mat covariance = cv::Mat::zeros(6, 6, CV_64F);
        for (int i = 0; i < 6; ++i) {
            const double deviation = i < 3 ? position : orientation;
            covariance.at<double>(i, i) = deviation * deviation;
        }
        return covariance;
    }
}  // namespace

std::optional<PoseKalmanFilter::StandardDeviations> estimatePoseMeasurementNoise(
    const EstimatedRobotPose& estimate, const CalibratedCamera& camera,
    const ApriltagFieldLayout& layout, const std::vector<ApriltagPoseEstimate>& tagPoses) {
    std::vector<cv::Point3d> points;
    std::vector<cv::Point2d> observed;
    for (const auto& tag : estimate.usedTags) {
        const auto corners = layout.getFieldTagCorners(tag.detection.id, tag.discriminator);
        if (!corners) return std::nullopt;
        for (size_t i = 0; i < corners->size(); ++i) {
            const auto& point = (*corners)[i];
            const auto& [x, y] = tag.detection.corners[(i + 2) % 4];
            if (!std::isfinite(x) || !std::isfinite(y)) return std::nullopt;
            points.emplace_back(point.x, point.y, point.z);
            observed.emplace_back(x, y);
        }
    }
    if (points.size() < 4) return std::nullopt;

    const auto values = pose_math::components(estimate.pose);
    for (double value : values)
        if (!std::isfinite(value)) return std::nullopt;
    auto covariance = geometryCovariance(values, camera, points, observed);
    if (!covariance)
        // Small or oblique tags can make the Jacobian unusable; distance and image scale still
        // provide uncertainty.
        covariance = fallbackCovariance(estimate, layout);

    if (estimate.usedTags.size() == 1) {
        const auto& used = estimate.usedTags.front();
        const auto tag = std::find_if(tagPoses.begin(), tagPoses.end(), [&](const auto& candidate) {
            return candidate.id == used.detection.id &&
                   candidate.discriminator == used.discriminator;
        });
        if (tag != tagPoses.end() && tag->errorAlt >= 0.0 && tag->getAmbiguity() >= 0.8) {
            const auto fieldPose = layout.getTagPose(tag->id, tag->discriminator);
            if (!fieldPose) return std::nullopt;
            Transform3d bestToRobot = -tag->poseBest - camera.getRobotToCamera();
            Transform3d alternateToRobot = -tag->poseAlt - camera.getRobotToCamera();
            const auto best = pose_math::components(*fieldPose + bestToRobot);
            const auto alternate = pose_math::components(*fieldPose + alternateToRobot);
            const double ambiguity = tag->getAmbiguity();
            const double weight = ambiguity / ((1.0 + ambiguity) * (1.0 + ambiguity));
            for (int i = 0; i < 6; ++i) {
                double delta = alternate[i] - best[i];
                if (i >= 3) delta = std::remainder(delta, 2.0 * std::numbers::pi);
                covariance->at<double>(i, i) += weight * delta * delta;
            }
        }
    }

    PoseKalmanFilter::StandardDeviations noise;
    for (int i = 0; i < 6; ++i) {
        const double variance = covariance->at<double>(i, i);
        if (!std::isfinite(variance) || variance < 0.0) return std::nullopt;
        noise[i] = boundedPoseStandardDeviation(i, std::sqrt(variance));
    }
    return noise;
}
