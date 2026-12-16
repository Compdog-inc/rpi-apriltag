#pragma once

#include <vector>
#include <array>
#include <opencv2/opencv.hpp>
#include "vision/CalibratedCamera.h"
#include "vision/CameraDetectionUpdate.h"
#include "apriltag/ApriltagPoseEstimate.h"

namespace StreamDecorator
{
    void draw2DTagOutlines(CameraDetectionUpdate &update);
    void draw3DTagOutlines(CameraDetectionUpdate &update, const CalibratedCamera &camera, const std::vector<ApriltagPoseEstimate> &tags, std::array<cv::Point3f, 4> tagCorners);
}