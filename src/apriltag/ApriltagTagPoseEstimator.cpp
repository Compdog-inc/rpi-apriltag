#include "apriltag/ApriltagPoseEstimator.h"

#include "opencv2/geometry.hpp"
#include "math/util/MathUtils.h"

std::vector<ApriltagPoseEstimate> ApriltagPoseEstimator::estimateTagPoses(
    const CalibratedCamera &camera, const CameraDetectionUpdate &update)
{
    std::vector<ApriltagPoseEstimate> tagPoses;
    tagPoses.reserve(update.objects.size());

    for (size_t i = 0; i < update.objects.size(); ++i)
    {
        const CameraDetectionObject &detection = update.objects[i];

        if (detection.type != CameraDetectionType::Apriltag)
        {
            continue; // Skip non-AprilTag detections
        }

        // reorder TL,TR,BR,BL to BR,BL,TL,TR for solvePnPGeneric
        std::vector<cv::Point2f> corners(
            {cv::Point2f(detection.corners[2].first, detection.corners[2].second),
             cv::Point2f(detection.corners[3].first, detection.corners[3].second),
             cv::Point2f(detection.corners[0].first, detection.corners[0].second),
             cv::Point2f(detection.corners[1].first, detection.corners[1].second)});

        for (int attempt = 0; attempt < 2; ++attempt)
        {
            std::vector<cv::Mat> rvecs;
            std::vector<cv::Mat> tvecs;
            cv::Mat reprojectionErrors;

            bool retval = false;

            try
            {
                retval = cv::solvePnPGeneric(
                    fieldLayout.getLocalTagCorners(), corners, camera.getCameraMatrix(),
                    camera.getDistortionCoeffs(), rvecs, tvecs,
                    false, // useExtrinsicGuess
                    cv::SOLVEPNP_IPPE_SQUARE, cv::noArray(), cv::noArray(), reprojectionErrors);
            }
            catch (const cv::Exception &)
            {
                continue;
            }

            double firstError = std::numeric_limits<double>::quiet_NaN();

            if (!reprojectionErrors.empty() && reprojectionErrors.total() > 0)
            {
                firstError = reprojectionErrors.at<float>(0);
            }

            if (retval && !rvecs.empty() && !tvecs.empty() && !std::isnan(firstError))
            {
                Eigen::Vector3d rvec1 = Eigen::Vector3d(
                    rvecs[0].at<double>(0), rvecs[0].at<double>(1), rvecs[0].at<double>(2));

                Eigen::Vector3d tvec1 = Eigen::Vector3d(
                    tvecs[0].at<double>(0), tvecs[0].at<double>(1), tvecs[0].at<double>(2));

                Transform3d pose1 =
                    convertEDNToNWU(Transform3d{Translation3d{tvec1}, Rotation3d{rvec1}});

                if (rvecs.size() > 1 && tvecs.size() > 1)
                {
                    Eigen::Vector3d rvec2 = Eigen::Vector3d(
                        rvecs[1].at<double>(0), rvecs[1].at<double>(1), rvecs[1].at<double>(2));

                    Eigen::Vector3d tvec2 = Eigen::Vector3d(
                        tvecs[1].at<double>(0), tvecs[1].at<double>(1), tvecs[1].at<double>(2));

                    Transform3d pose2 =
                        convertEDNToNWU(Transform3d{Translation3d{tvec2}, Rotation3d{rvec2}});

                    tagPoses.emplace_back(detection.id, pose1, firstError, pose2,
                                          reprojectionErrors.at<float>(1), i);
                }
                else
                {
                    tagPoses.emplace_back(detection.id, pose1, firstError, Transform3d(), -1.0, i);
                }

                break;
            }

            if (attempt == 0)
            {
                corners[0].x -= 0.001f;
                corners[0].y -= 0.001f;
            }
        }
    }

    return tagPoses;
}

bool ApriltagPoseEstimator::tryAssignTagDiscriminators(std::vector<ApriltagPoseEstimate> &tagPoses,
                                                       const CalibratedCamera &camera,
                                                       const CameraDetectionUpdate &update,
                                                       const Pose2d &robotPose)
{
    (void)update; // Unused parameter

    const std::vector<ApriltagFieldPosition> &allTags = fieldLayout.getAllTags();
    bool allAssigned = true;

    for (auto &tag : tagPoses)
    {
        if (tag.discriminator != 0)
        {
            continue; // Already assigned
        }

        Transform3d tagToRobotBest = -tag.poseBest - camera.getRobotToCamera();
        Transform3d tagToRobotAlt = -tag.poseAlt - camera.getRobotToCamera();

        double lowestError = std::numeric_limits<double>::max();
        uint8_t bestDiscriminator = 0;

        for (const auto &fieldTag : allTags)
        {
            if (fieldTag.id == tag.id)
            {
                // resolve pose ambiguity by comparing to current robot pose
                Pose3d robotPoseBest = fieldTag.pose + tagToRobotBest;
                Pose3d robotPoseAlt = fieldTag.pose + tagToRobotAlt;

                double distanceBest = robotPoseBest.getTranslation()
                                          .getDistance(Translation3d(robotPose.getTranslation()))
                                          .value();
                double distanceAlt = robotPoseAlt.getTranslation()
                                         .getDistance(Translation3d(robotPose.getTranslation()))
                                         .value();

                // estimate tag's pose on field
                Pose3d estimatedTagPose =
                    Pose3d(robotPose)
                        .wpilibPlus(camera.getRobotToCamera())
                        .wpilibPlus(distanceBest < distanceAlt ? tag.poseBest : tag.poseAlt);
                Translation3d estimatedTagForwardVector =
                    Translation3d(1.0_m, 0.0_m, 0.0_m).rotateBy(estimatedTagPose.getRotation());

                // distance error
                double distance =
                    (estimatedTagPose.getTranslation() - fieldTag.pose.getTranslation())
                        .magnitude()
                        .value();

                // orientation error
                Translation3d fieldTagForwardVector =
                    Translation3d(1.0_m, 0.0_m, 0.0_m).rotateBy(fieldTag.pose.getRotation());
                double tagDotProduct =
                    estimatedTagForwardVector.getX().value() *
                        fieldTagForwardVector.getX().value() +
                    estimatedTagForwardVector.getY().value() *
                        fieldTagForwardVector.getY().value() +
                    estimatedTagForwardVector.getZ().value() * fieldTagForwardVector.getZ().value();

                double error =
                    distance + (1.0 - tagDotProduct); // Combine distance and orientation error

                if (error < lowestError)
                {
                    lowestError = error;
                    bestDiscriminator = fieldTag.discriminator;
                }
            }
        }

        tag.discriminator = bestDiscriminator;

        if (bestDiscriminator == 0)
        {
            allAssigned = false; // Could not assign a discriminator
        }
    }

    return allAssigned;
}

