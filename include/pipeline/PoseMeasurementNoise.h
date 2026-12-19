#pragma once

#include "apriltag/ApriltagPoseEstimator.h"
#include "pipeline/PoseKalmanFilter.h"

PoseKalmanFilter::StandardDeviations estimatePoseMeasurementNoise(
    const EstimatedRobotPose &estimate, const std::vector<ApriltagPoseEstimate> &tagPoses,
    const CalibratedCamera &camera);
