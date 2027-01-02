#pragma once

#include <array>
#include <chrono>
#include <opencv2/opencv.hpp>
#include <vector>

#include "math/geometry/Rotation3d.h"
#include "units.h"

using namespace units::literals;
using namespace units::length;
using namespace units::angle;

enum class CameraDetectionType {
    Apriltag,
    ColorBlob,
    ColorCode,
    ObjectDetection,
};

/**
 * @brief Represents a detected object from the camera (Apriltag, ColorBlob, or
 * ObjectDetection).
 */
struct CameraDetectionObject {
    /**
     * @brief The id of the object
     */
    uint8_t id;

    /**
     * @brief The type of the object
     */
    CameraDetectionType type;

    /**
     * @brief The confidence of the detection
     * For apriltags and color detection always 1
     */
    double confidence;

    /**
     * @brief The perspective-corrected yaw of the object in radians from the
     * cursor
     */
    radian_t yaw;

    /**
     * @brief The perspective-corrected pitch of the object in radians from the
     * cursor
     */
    radian_t pitch;

    /**
     * @brief The perspective-corrected yaw and pitch of the line from the lens to
     * the object position on the sensor
     */
    Rotation3d centerYawPitch;

    /**
     * @brief The (2d) roll of the object in radians as provided by the AIVision
     * sensor Only valid for ColorCode detections, otherwise 0
     */
    radian_t roll;

    /**
     * @brief The area of the object as a fraction of the camera's resolution
     * From 0 to 1, where 1 is the entire camera's view
     */
    double area;

    /**
     * @brief The corners of the object in the image
     * The order is TL, TR, BR, BL
     */
    std::array<std::pair<double, double>, 4> corners;
};

/**
 * @brief Represents a camera detection update, including the timestamp and
 * detected objects.
 */
struct CameraDetectionUpdate {
    /**
     * @brief The update timestamp in seconds
     */
    units::time::second_t timestamp;
    std::chrono::steady_clock::time_point captureTime{};
    double captureMs = 0.0;
    double grabMs = 0.0;
    double detectionMs = 0.0;

    /**
     * @brief The objects detected
     */
    std::vector<CameraDetectionObject> objects;

    cv::Mat bgrFrame;
};