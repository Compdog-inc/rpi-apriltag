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

void ApriltagPoseEstimator::updateRobotOrientation(units::time::second_t timestamp,
                                                   const Rotation2d &orientation)
{
    orientationBuffer.addSample(timestamp, orientation);
}

std::optional<Rotation2d> ApriltagPoseEstimator::getRobotOrientationAt(
    units::time::second_t timestamp) const
{
    return orientationBuffer.sampleAt(timestamp);
}

std::optional<EstimatedRobotPose> ApriltagPoseEstimator::estimateLowestAmbiguity(
    const CalibratedCamera &camera, const CameraDetectionUpdate &update,
    const std::vector<ApriltagPoseEstimate> &tagPoses)
{
    double lowestAmbiguity = std::numeric_limits<double>::max();
    ApriltagPoseEstimate bestTagPose;
    meter_t bestTagDistance = 0_m;

    for (const auto &tagPose : tagPoses)
    {
        double ambiguity = tagPose.getAmbiguity();
        if (ambiguity < lowestAmbiguity)
        {
            lowestAmbiguity = ambiguity;
            bestTagPose = tagPose;
            bestTagDistance = tagPose.poseBest.getTranslation().magnitude();
        }
    }

    if (lowestAmbiguity < std::numeric_limits<double>::max())
    {
        std::optional<Pose3d> tagPoseOnField =
            fieldLayout.getTagPose(bestTagPose.id, bestTagPose.discriminator);

        if (!tagPoseOnField.has_value())
        {
            return std::nullopt;
        }

        Transform3d tagToRobot = -bestTagPose.poseBest - camera.getRobotToCamera();
        Pose3d robotPose = tagPoseOnField.value() + tagToRobot;

        return EstimatedRobotPose{
            .pose = robotPose,
            .timestamp = update.timestamp,
            .usedTags = {{update.objects[bestTagPose.cameraObjectIndex], bestTagPose.discriminator}},
            .averageTagDistance = bestTagDistance,
        };
    }

    return std::nullopt;
}

std::optional<EstimatedRobotPose> ApriltagPoseEstimator::estimateClosestToFloor(
    const CalibratedCamera &camera, const CameraDetectionUpdate &update,
    const std::vector<ApriltagPoseEstimate> &tagPoses)
{
    double closestZ = std::numeric_limits<double>::max();
    Pose3d bestRobotPose;
    size_t bestTagObjectIndex = 0;
    uint8_t bestDiscriminator = 0;
    meter_t bestTagDistance = 0_m;

    for (const auto &tagPose : tagPoses)
    {
        for (const ApriltagFieldPosition &fieldTag : fieldLayout.getAllTags())
        {
            if (fieldTag.id != tagPose.id ||
                (tagPose.discriminator != 0 && fieldTag.discriminator != tagPose.discriminator))
                continue;

            Transform3d tagToRobotBest = -tagPose.poseBest - camera.getRobotToCamera();
            Transform3d tagToRobotAlt = -tagPose.poseAlt - camera.getRobotToCamera();
            Pose3d robotPoseBest = fieldTag.pose + tagToRobotBest;
            Pose3d robotPoseAlt = fieldTag.pose + tagToRobotAlt;

            if (std::abs(robotPoseBest.getZ().value()) < closestZ)
            {
                closestZ = std::abs(robotPoseBest.getZ().value());
                bestRobotPose = robotPoseBest;
                bestTagObjectIndex = tagPose.cameraObjectIndex;
                bestDiscriminator = fieldTag.discriminator;
                bestTagDistance = tagPose.poseBest.getTranslation().magnitude();
            }

            if (tagPose.errorAlt >= 0.0 && std::abs(robotPoseAlt.getZ().value()) < closestZ)
            {
                closestZ = std::abs(robotPoseAlt.getZ().value());
                bestRobotPose = robotPoseAlt;
                bestTagObjectIndex = tagPose.cameraObjectIndex;
                bestDiscriminator = fieldTag.discriminator;
                bestTagDistance = tagPose.poseAlt.getTranslation().magnitude();
            }
        }
    }

    if (closestZ < std::numeric_limits<double>::max())
    {
        return EstimatedRobotPose{
            .pose = bestRobotPose,
            .timestamp = update.timestamp,
            .usedTags = {{update.objects[bestTagObjectIndex], bestDiscriminator}},
            .averageTagDistance = bestTagDistance,
        };
    }

    return std::nullopt;
}

std::optional<EstimatedRobotPose> ApriltagPoseEstimator::estimateClosestToPose(
    const CalibratedCamera &camera, const CameraDetectionUpdate &update,
    const std::vector<ApriltagPoseEstimate> &tagPoses, const Pose2d &referencePose)
{
    double closestDistance = std::numeric_limits<double>::max();
    Pose3d bestRobotPose;
    size_t bestTagObjectIndex = 0;
    uint8_t bestDiscriminator = 0;
    meter_t bestTagDistance = 0_m;

    for (const auto &tagPose : tagPoses)
    {
        std::optional<Pose3d> tagPoseOnField =
            fieldLayout.getTagPose(tagPose.id, tagPose.discriminator);

        if (!tagPoseOnField.has_value())
        {
            continue;
        }

        Transform3d tagToRobotBest = -tagPose.poseBest - camera.getRobotToCamera();
        Transform3d tagToRobotAlt = -tagPose.poseAlt - camera.getRobotToCamera();
        Pose3d robotPoseBest = tagPoseOnField.value() + tagToRobotBest;
        Pose3d robotPoseAlt = tagPoseOnField.value() + tagToRobotAlt;

        double distanceBest = robotPoseBest.getTranslation()
                                  .getDistance(Translation3d(referencePose.getTranslation()))
                                  .value();
        double distanceAlt = robotPoseAlt.getTranslation()
                                 .getDistance(Translation3d(referencePose.getTranslation()))
                                 .value();

        if (distanceBest < closestDistance)
        {
            closestDistance = distanceBest;
            bestRobotPose = robotPoseBest;
            bestTagObjectIndex = tagPose.cameraObjectIndex;
            bestDiscriminator = tagPose.discriminator;
            bestTagDistance = tagPose.poseBest.getTranslation().magnitude();
        }

        if (distanceAlt < closestDistance)
        {
            closestDistance = distanceAlt;
            bestRobotPose = robotPoseAlt;
            bestTagObjectIndex = tagPose.cameraObjectIndex;
            bestDiscriminator = tagPose.discriminator;
            bestTagDistance = tagPose.poseAlt.getTranslation().magnitude();
        }
    }

    if (closestDistance < std::numeric_limits<double>::max())
    {
        return EstimatedRobotPose{
            .pose = bestRobotPose,
            .timestamp = update.timestamp,
            .usedTags = {{update.objects[bestTagObjectIndex], bestDiscriminator}},
            .averageTagDistance = bestTagDistance,
        };
    }

    return std::nullopt;
}

std::optional<EstimatedRobotPose> ApriltagPoseEstimator::estimateAveragePose(
    const CalibratedCamera &camera, const CameraDetectionUpdate &update,
    const std::vector<ApriltagPoseEstimate> &tagPoses)
{
    Eigen::Vector3d weightedTranslationSum(0, 0, 0);
    Eigen::Quaterniond weightedRotationSum(0, 0, 0, 0);
    double totalWeight = 0.0;
    meter_t totalDistance = 0_m;
    int validTagCount = 0;
    std::vector<EstimatedTag> usedTags;

    for (const auto &tagPose : tagPoses)
    {
        std::optional<Pose3d> tagPoseOnField =
            fieldLayout.getTagPose(tagPose.id, tagPose.discriminator);

        if (!tagPoseOnField.has_value())
        {
            continue;
        }

        Transform3d tagToRobotBest = -tagPose.poseBest - camera.getRobotToCamera();
        Pose3d robotPoseBest = tagPoseOnField.value() + tagToRobotBest;

        double weight = 1.0 / (tagPose.getAmbiguity() + 1e-6); // Avoid division by zero
        weightedTranslationSum += weight * robotPoseBest.getTranslation().getVector();
        weightedRotationSum.coeffs() +=
            weight * robotPoseBest.getRotation().getQuaternion().coeffs();
        totalWeight += weight;

        totalDistance += tagPose.poseBest.getTranslation().magnitude();
        usedTags.push_back({update.objects[tagPose.cameraObjectIndex], tagPose.discriminator});
        validTagCount++;
    }

    if (totalWeight > 0)
    {
        Translation3d averageTranslation(weightedTranslationSum / totalWeight);
        Rotation3d averageRotation(weightedRotationSum.normalized());
        Pose3d averageRobotPose(averageTranslation, averageRotation);

        return EstimatedRobotPose{
            .pose = averageRobotPose,
            .timestamp = update.timestamp,
            .usedTags = std::move(usedTags),
            .averageTagDistance = validTagCount > 0 ? totalDistance / validTagCount : 0_m};
    }

    return std::nullopt;
}

std::optional<EstimatedRobotPose> ApriltagPoseEstimator::estimateDistanceTrigSolve(
    const CalibratedCamera &camera, const CameraDetectionUpdate &update,
    const std::vector<ApriltagPoseEstimate> &tagPoses)
{
    if (tagPoses.empty())
    {
        return std::nullopt; // No valid AprilTag detected
    }

    std::optional<Rotation2d> robotOrientation = getRobotOrientationAt(update.timestamp);
    if (!robotOrientation.has_value())
    {
        return std::nullopt; // Robot orientation not available
    }

    double closestDistance = std::numeric_limits<double>::max();
    const ApriltagPoseEstimate *bestTagPose = nullptr;
    for (const auto &tagPose : tagPoses)
    {
        double distance = tagPose.poseBest.getTranslation().magnitude().value();
        if (distance < closestDistance)
        {
            closestDistance = distance;
            bestTagPose = &tagPose;
        }
    }

    if (bestTagPose == nullptr)
        return std::nullopt;
    const size_t bestTagObjectIndex = bestTagPose->cameraObjectIndex;

    std::optional<Pose3d> tagPoseOnField =
        fieldLayout.getTagPose(bestTagPose->id, bestTagPose->discriminator);
    if (!tagPoseOnField.has_value())
    {
        return std::nullopt; // Tag pose not found in field layout
    }

    Rotation2d heading = robotOrientation.value();

    Translation2d cameraToTag = Translation3d(bestTagPose->poseBest.getTranslation().magnitude(),
                                              -update.objects[bestTagObjectIndex].centerYawPitch)
                                    .rotateBy(camera.getRobotToCamera().getRotation())
                                    .toTranslation2d()
                                    .rotateBy(heading);

    Translation2d fieldToCamera =
        tagPoseOnField.value().getTranslation().toTranslation2d() - cameraToTag;
    Translation2d cameraToRobot =
        (-camera.getRobotToCamera().getTranslation().toTranslation2d()).rotateBy(heading);

    Pose2d robotPose = Pose2d(fieldToCamera + cameraToRobot, heading);

    return EstimatedRobotPose{
        .pose = Pose3d(robotPose),
        .timestamp = update.timestamp,
        .usedTags = {{update.objects[bestTagObjectIndex], bestTagPose->discriminator}},
        .averageTagDistance = bestTagPose->poseBest.getTranslation().magnitude(),
    };
}

std::optional<EstimatedRobotPose> ApriltagPoseEstimator::estimatePnp(
    const CalibratedCamera &camera, const CameraDetectionUpdate &update,
    const std::vector<ApriltagPoseEstimate> &tagPoses)
{
    if (tagPoses.size() < 2)
    {
        return std::nullopt; // Not enough tags for PnP
    }

    std::vector<cv::Point3f> objectPoints;
    std::vector<cv::Point2f> imagePoints;
    objectPoints.reserve(tagPoses.size() * 4);
    imagePoints.reserve(tagPoses.size() * 4);

    meter_t totalDistance = 0_m;
    std::vector<EstimatedTag> usedTags;

    for (const auto &tagPose : tagPoses)
    {
        std::optional<std::array<cv::Point3f, 4>> tagCorners =
            fieldLayout.getFieldTagCorners(tagPose.id, tagPose.discriminator);
        if (!tagCorners.has_value())
        {
            continue; // Skip if tag corners are not available
        }

        objectPoints.insert(objectPoints.end(), tagCorners.value().begin(),
                            tagCorners.value().end());

        const auto &imageCorners = update.objects[tagPose.cameraObjectIndex].corners;

        // object corners are stored as TL,TR,BR,BL but we need to reorder to
        // BR,BL,TL,TR
        imagePoints.emplace_back(imageCorners[2].first,
                                 imageCorners[2].second); // BR
        imagePoints.emplace_back(imageCorners[3].first,
                                 imageCorners[3].second); // BL
        imagePoints.emplace_back(imageCorners[0].first,
                                 imageCorners[0].second); // TL
        imagePoints.emplace_back(imageCorners[1].first,
                                 imageCorners[1].second); // TR

        totalDistance += tagPose.poseBest.getTranslation().magnitude();
        usedTags.push_back({update.objects[tagPose.cameraObjectIndex], tagPose.discriminator});
    }

    if (imagePoints.size() < 8)
    {
        return std::nullopt; // Not enough points for PnP
    }

    cv::Mat rvec(3, 1, CV_64F);
    cv::Mat tvec(3, 1, CV_64F);

    cv::solvePnP(objectPoints, imagePoints, camera.getCameraMatrix(), camera.getDistortionCoeffs(),
                 rvec, tvec, false, cv::SOLVEPNP_SQPNP);

    Eigen::Vector3d rvecVec(rvec.at<double>(0), rvec.at<double>(1), rvec.at<double>(2));
    Eigen::Vector3d tvecVec(tvec.at<double>(0), tvec.at<double>(1), tvec.at<double>(2));

    Transform3d tagToCamera =
        convertEDNToNWU(Transform3d{Translation3d(tvecVec), Rotation3d(rvecVec)});

    Pose3d robotPose = Pose3d{}.wpilibPlus(-tagToCamera - camera.getRobotToCamera());

    return EstimatedRobotPose{.pose = robotPose,
                              .timestamp = update.timestamp,
                              .usedTags = std::move(usedTags),
                              .averageTagDistance = totalDistance / (imagePoints.size() / 4)};
}

std::optional<EstimatedRobotPose> ApriltagPoseEstimator::estimatePnpConstrained(
    const CalibratedCamera &camera, const CameraDetectionUpdate &update,
    const std::vector<ApriltagPoseEstimate> &tagPoses, const Pose2d &seedPose, bool headingFree,
    double headingScaleFactor)
{
    // TODO: implement by copying CasADi script from photonvision
    // TODO: probably wont use tho at least for override bcuz camera resolution
    // means we can't see multiple tags most of the time
    (void)camera;
    (void)update;
    (void)tagPoses;
    (void)seedPose;
    (void)headingFree;
    (void)headingScaleFactor;
    return std::nullopt;
}