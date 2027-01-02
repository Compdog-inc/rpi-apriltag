#pragma once

#include <array>
#include <optional>
#include <string>
#include <thread>
#include <unordered_set>

extern "C" {
#include <apriltag.h>
#include <tagCircle21h7.h>
}

#include "Eigen/Dense"
#include "device/camera.h"
#include "logger.h"
#include "math/geometry/Transform3d.h"
#include "opencv2/geometry.hpp"
#include "vision/CameraCalibration.h"
#include "vision/CameraDetectionUpdate.h"

enum class SingleTagPoseAlgorithm {
    LOWEST_AMBIGUITY,
    CLOSEST_TO_FLOOR,
    CLOSEST_TO_POSE,
    AVERAGE_POSE,
    DISTANCE_TRIG_SOLVE
};

struct ApriltagDetectorSettings {
    std::string tagFamily = "circle21h7";
    std::unordered_set<uint8_t> tagFilterIds;
    double decimate = 1.0;
    double blur = 0.0;
    uint8_t threads = 4;
    double decisionMargin = 30.0;
    bool refineEdges = true;
    bool enablePoseEstimation = false;
    bool snapRobotPoseToFloor = false;
    bool alwaysUseSingleTagPoseEstimation = false;
    SingleTagPoseAlgorithm singleTagPoseAlgorithm = SingleTagPoseAlgorithm::LOWEST_AMBIGUITY;
};

/**
 * @brief Wrapper class around a camera that includes calibration
 * data and update timestamping.
 */
class CalibratedCamera {
public:
    CalibratedCamera(Camera&& camera, Transform3d robotToCamera, Eigen::Matrix3d cameraMatrix,
                     std::array<double, 8> distortionCoeffs);
    CalibratedCamera(Camera&& camera, Transform3d robotToCamera);
    ~CalibratedCamera();

    static Eigen::Matrix3d createCameraMatrix(double fx, double fy, double cx, double cy);

    /**
     * @brief Returns the set of apriltag IDs that the apriltag detector will
     * detect.
     * @return The set of apriltag IDs to detect.
     */
    const std::unordered_set<uint8_t>& getTagIdFilter() const {
        return tagIdFilter;
    }

    /**
     * @brief Set a filter for the apriltag IDs that the apriltag detector will
     * detect.
     * @param tagIdFilter The set of apriltag IDs to detect. If empty, all
     * apriltags will be detected.
     */
    void setTagIdFilter(std::unordered_set<uint8_t> tagIdFilter) {
        this->tagIdFilter = tagIdFilter;
    }

    /**
     * @brief Returns a new camera detection update after waiting for a frame
     */
    std::optional<CameraDetectionUpdate> waitForUpdate();

    /**
     * @brief Returns the timestamp of the last camera detection update in
     * microseconds.
     */
    int64_t getLastUpdateTimestamp() const;

    /**
     * @brief Returns true if the camera is connected and responding.
     */
    bool isConnected();

    CameraSettings getCameraSettings() const {
        return camera.getSettings();
    }

    bool setCameraSettings(const CameraSettings& settings) {
        return camera.setSettings(settings);
    }

    void setCameraMatrix(const Eigen::Matrix3d& cameraMatrix);
    void setCalibration(const std::optional<CameraCalibration>& calibration, int width, int height);
    bool hasCalibration() const {
        return calibrated;
    }

    ApriltagDetectorSettings getDetectorSettings() const {
        return detectorSettings;
    }

    void setDetectorSettings(const ApriltagDetectorSettings& settings) {
        detectorSettings = settings;
    }

    /**
     * @brief Sets the transform from the robot to the camera frame.
     * @note This is not timestamp-compensated!! If needed in the future
     * a timestamped transform buffer can be added.
     */
    void setRobotToCamera(Transform3d robotToCamera) {
        this->robotToCamera = robotToCamera;
    }

    /**
     * @brief Returns the transform from the robot to the camera frame.
     */
    Transform3d getRobotToCamera() const {
        return robotToCamera;
    }

    /**
     * @brief Returns the camera matrix from the camera calibration (OpenCV).
     */
    cv::Mat getCameraMatrix() const {
        return cameraMatrix;
    }

    /**
     * @brief Returns the distortion coefficients from the camera calibration
     * (OpenCV).
     */
    cv::Mat getDistortionCoeffs() const {
        return distortionCoeffs;
    }

    /**
     * @brief Sets the cursor position in normalized image coordinates (-1 to 1).
     * (0, 0) is the optical center of the camera.
     * @param x The x-coordinate of the cursor in normalized image coordinates.
     * @param y The y-coordinate of the cursor in normalized image coordinates.
     */
    void setCursor(double x, double y) {
        cursor = {x, y};
    }

    /**
     * @brief Returns the current cursor position in normalized image coordinates.
     * @return The current cursor position in normalized image coordinates as a
     * pair of doubles.
     */
    std::pair<double, double> getCursor() const {
        return cursor;
    }

    /**
     * @brief Returns the horizontal field of view of the camera in degrees.
     * @return The horizontal field of view in degrees.
     */
    degree_t getFovX() const;

    /**
     * @brief Returns the vertical field of view of the camera in degrees.
     * @return The vertical field of view in degrees.
     */
    degree_t getFovY() const;

    /**
     * @brief Returns the width of the camera image in pixels.
     * @return The width of the camera image in pixels.
     */
    int16_t getWidth() const;

    /**
     * @brief Returns the height of the camera image in pixels.
     * @return The height of the camera image in pixels.
     */
    int16_t getHeight() const;

private:
    Camera camera;
    Transform3d robotToCamera;

    cv::Mat cameraMatrix;
    cv::Mat distortionCoeffs;
    bool calibrated = false;

    std::pair<double, double> cursor = {0.0, 0.0};

    std::unordered_set<uint8_t> tagIdFilter;

    apriltag_detector_t* detector = nullptr;
    apriltag_family_t* tagFamily = nullptr;
    ApriltagDetectorSettings detectorSettings;

    uint64_t lastUpdateTimestampUs = 0;

    std::shared_ptr<spdlog::logger> logger = Logger::get("CalibratedCamera");
};