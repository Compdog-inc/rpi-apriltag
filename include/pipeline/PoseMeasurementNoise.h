#pragma once

#include "apriltag/ApriltagPoseEstimator.h"
#include "pipeline/PoseKalmanFilter.h"

std::optional<PoseKalmanFilter::StandardDeviations> estimatePoseMeasurementNoise(
    const EstimatedRobotPose &estimate, const CalibratedCamera &camera,
    const ApriltagFieldLayout &layout, const std::vector<ApriltagPoseEstimate> &tagPoses = {});
