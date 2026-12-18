#pragma once

#include <optional>
#include <vector>

#include "apriltag/ApriltagFieldLayout.h"
#include "apriltag/ApriltagPoseEstimate.h"
#include "math/geometry/Pose2d.h"
#include "math/geometry/Pose3d.h"
#include "math/geometry/Rotation3d.h"
#include "math/interpolation/TimeInterpolatableBuffer.h"
#include "vision/CalibratedCamera.h"

/**
 * @brief Represents an estimated pose of the robot on the field based on
 * detected AprilTags.
 */
struct EstimatedTag
{
    CameraDetectionObject detection;
    uint8_t discriminator;
};

struct EstimatedRobotPose
{
    /**
     * @brief The estimated pose of the robot on the field.
     */
    Pose3d pose;

    /**
     * @brief The timestamp of the camera detection update that was used to
     * estimate the robot pose.
     */
    units::time::second_t timestamp;

    /**
     * @brief The apriltag objects that were used to estimate the robot pose.
     */
    std::vector<EstimatedTag> usedTags;

    /**
     * @brief The average distance to the apriltags that were used to estimate the
     * robot pose.
     */
    meter_t averageTagDistance;
};

/**
 * @brief Estimates the pose of the robot on the field based on detected
 * AprilTags and a known field layout.
 */
class ApriltagPoseEstimator
{
public:
    /**
     * @brief Constructs an ApriltagPoseEstimator with a given field layout.
     */
    ApriltagPoseEstimator(const ApriltagFieldLayout &layout)
        : fieldLayout(layout), orientationBuffer(1.0_s, Rotation2d::interpolate) {}

    /**
     * @brief Estimates the poses of the detected AprilTags in the camera frame.
     */
    std::vector<ApriltagPoseEstimate> estimateTagPoses(const CalibratedCamera &camera,
                                                       const CameraDetectionUpdate &update);

    /**
     * @brief Attempts to assign discriminators to the detected tags by
     * matching between the robot orientation/position on the field
     * and the possible locations of each tag id.
     *
     * @return True if all tags were successfully assigned a discriminator, false
     * otherwise. If this returns false, you can manually assign the
     * discriminators based on other program knowledge of what the robot is
     * looking at.
     */
    bool tryAssignTagDiscriminators(std::vector<ApriltagPoseEstimate> &tagPoses,
                                    const CalibratedCamera &camera,
                                    const CameraDetectionUpdate &update, const Pose2d &robotPose);

    /**
     * @brief Estimates the pose of the robot on the field based on the detected
     * AprilTags, field layout, and their estimated poses in the camera frame.
     * @note Strategy - Only use the lowest ambiguity tag pose
     */
    std::optional<EstimatedRobotPose> estimateLowestAmbiguity(
        const CalibratedCamera &camera, const CameraDetectionUpdate &update,
        const std::vector<ApriltagPoseEstimate> &tagPoses);
    /**
     * @brief Estimates the pose of the robot on the field based on the detected
     * AprilTags, field layout, and their estimated poses in the camera frame.
     * @note Strategy - Only use the tag pose that puts the robot closest to the
     * floor (z = 0)
     */
    std::optional<EstimatedRobotPose> estimateClosestToFloor(
        const CalibratedCamera &camera, const CameraDetectionUpdate &update,
        const std::vector<ApriltagPoseEstimate> &tagPoses);
    /**
     * @brief Estimates the pose of the robot on the field based on the detected
     * AprilTags, field layout, and their estimated poses in the camera frame.
     * @note Strategy - Only use the tag pose that puts the robot closest to the
     * reference pose
     */
    std::optional<EstimatedRobotPose> estimateClosestToPose(
        const CalibratedCamera &camera, const CameraDetectionUpdate &update,
        const std::vector<ApriltagPoseEstimate> &tagPoses, const Pose2d &referencePose);
    /**
     * @brief Estimates the pose of the robot on the field based on the detected
     * AprilTags, field layout, and their estimated poses in the camera frame.
     * @note Strategy - Use a weighted average of all (best) tag poses, weighted
     * by their ambiguity
     */
    std::optional<EstimatedRobotPose> estimateAveragePose(
        const CalibratedCamera &camera, const CameraDetectionUpdate &update,
        const std::vector<ApriltagPoseEstimate> &tagPoses);
    /**
     * @brief Estimates the pose of the robot on the field based on the detected
     * AprilTags, field layout, and their estimated poses in the camera frame.
     * @note Strategy - Use the camera's best object tag pose to solve for robot
     * pose using robot heading, distance to tag, and angle to tag.
     */
    std::optional<EstimatedRobotPose> estimateDistanceTrigSolve(
        const CalibratedCamera &camera, const CameraDetectionUpdate &update,
        const std::vector<ApriltagPoseEstimate> &tagPoses);

    /**
     * @brief Estimates the pose of the robot on the field based on the detected
     * AprilTags, field layout, and their estimated poses in the camera frame.
     * @note Strategy - Use the corners of all visible apriltags to solve for
     * robot pose using unconstrained PnP.
     */
    std::optional<EstimatedRobotPose> estimatePnp(
        const CalibratedCamera &camera, const CameraDetectionUpdate &update,
        const std::vector<ApriltagPoseEstimate> &tagPoses);

    /**
     * Copied from photonvision
     * @brief Returns the estimated position of the robot by solving a
     * constrained version of the Perspective-n-Point problem
     * with the robot's drivebase flat on the floor.
     */
    std::optional<EstimatedRobotPose> estimatePnpConstrained(
        const CalibratedCamera &camera, const CameraDetectionUpdate &update,
        const std::vector<ApriltagPoseEstimate> &tagPoses, const Pose2d &seedPose, bool headingFree,
        double headingScaleFactor);

    /**
     * @brief Updates the robot's orientation at a given timestamp.
     * @param timestamp The timestamp of the update in seconds.
     * @param orientation The robot's orientation at the given timestamp.
     */
    void updateRobotOrientation(units::time::second_t timestamp, const Rotation2d &orientation);

    /**
     * @brief Sets the field layout to use for estimating the robot's pose.
     * @param layout The field layout to use.
     */
    void setFieldLayout(const ApriltagFieldLayout &layout)
    {
        fieldLayout = layout;
    }

    const ApriltagFieldLayout &getFieldLayout() const
    {
        return fieldLayout;
    }

private:
    /**
     * @brief Returns the robot's orientation at a given timestamp, if available.
     * @param timestamp The timestamp of the camera detection update in seconds.
     */
    std::optional<Rotation2d> getRobotOrientationAt(units::time::second_t timestamp) const;

    ApriltagFieldLayout fieldLayout;
    TimeInterpolatableBuffer<Rotation2d> orientationBuffer;
};