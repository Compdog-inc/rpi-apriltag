#pragma once

#include <filesystem>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include "vision/CalibratedCamera.h"

struct CameraData {
    CameraDevice device{};
    std::string physicalId;
    std::string displayName;
    Transform3d robotToCamera;
    std::unordered_set<CameraCalibration, CameraCalibrationHash> calibrations;
    CameraSettings cameraSettings;
    ApriltagDetectorSettings detectionSettings;
};

using CameraPreferencesMap = std::unordered_map<std::string, CameraData>;

namespace camera_preferences {
    std::filesystem::path settingsPath();
    nlohmann::json deviceToJson(const CameraDevice& device);
    nlohmann::json robotToCameraToJson(const Transform3d& transform);
    Transform3d robotToCameraFromJson(const nlohmann::json& value,
                                      const Transform3d& current = Transform3d());
    nlohmann::json poseToJson(const Pose3d& pose);
    void load(const std::filesystem::path& path, CameraPreferencesMap& preferences);
    void readDocument(const nlohmann::json& document, CameraPreferencesMap& preferences);
    bool save(const std::filesystem::path& path, const CameraPreferencesMap& preferences);
    CameraSettings makeCameraSettings(const CameraData& saved);
    void readCameraSettings(const nlohmann::json& settings, CameraData& next);
    nlohmann::json cameraSettingsToJson(const CameraSettings& settings);
    nlohmann::json detectionSettingsToJson(const ApriltagDetectorSettings& settings);
    void readDetectionSettings(const nlohmann::json& settings, ApriltagDetectorSettings& next);
    nlohmann::json modeToJson(const CameraMode& mode);
    CameraMode modeFromJson(const nlohmann::json& mode);
}  // namespace camera_preferences
