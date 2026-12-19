#pragma once

#include "math/geometry/Transform3d.h"

struct ApriltagPoseEstimate
{
    /**
     * @brief The ID of the AprilTag.
     */
    uint8_t id;

    /**
     * @brief The unique identifier for the AprilTag.
     */
    uint8_t discriminator;

    /**
     * @brief The best (lowest reprojection error) pose estimate of the AprilTag
     * in the camera frame.
     */
    Transform3d poseBest;

    /**
     * @brief The alternate pose estimate of the AprilTag in the camera frame.
     */
    Transform3d poseAlt;

    /**
     * @brief The reprojection error of the best pose estimate.
     */
    double errorBest;

    /**
     * @brief The reprojection error of the alternate pose estimate.
     */
    double errorAlt;

    /**
     * @brief The index of the camera detection object that corresponds to this
     * AprilTag pose estimate.
     */
    size_t cameraObjectIndex;

    bool ambiguityResolved = false;

    /**
     * @brief Construct a new ApriltagPoseEstimate object.
     */
    ApriltagPoseEstimate()
        : id(0),
          discriminator(0),
          poseBest(),
          poseAlt(),
          errorBest(-1.0),
          errorAlt(-1.0),
          cameraObjectIndex(-1) {}

    /**
     * @brief Construct a new ApriltagPoseEstimate object from two pose estimates.
     * The best is determined automatically based on lowest reprojection error.
     *
     * @param pose1 The first pose estimate.
     * @param error1 The reprojection error of the first pose estimate.
     * @param pose2 The second pose estimate.
     * @param error2 The reprojection error of the second pose estimate.
     */
    ApriltagPoseEstimate(uint8_t id, const Transform3d &pose1, double error1,
                         const Transform3d &pose2, double error2, size_t cameraObjectIndex);

    /**
     * @brief The ambiguity of the pose estimate.
     */
    double getAmbiguity() const;
};