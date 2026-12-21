#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include <nlohmann/json.hpp>

#include "vision/CalibratedCamera.h"
#include "vision/StreamSettings.h"

struct CameraPreferences
{
    CameraDevice device;
    std::string physicalId;
    std::string displayName;
    bool configured = false;
    bool active = false;
    Transform3d robotToCamera;
    std::optional<CameraCalibration> calibration;
    StreamSettings stream;
    uint8_t modeIndex = 0;
    bool autoExposure = true;
    int32_t exposure = -9;
    int32_t brightness = 0;
    int32_t gain = 0;
    BacklightCompensation backlightCompensation = BacklightCompensation::OFF;
    ApriltagDetectorSettings detection;
    std::unordered_set<uint8_t> tagIds;
};

using CameraPreferencesMap = std::unordered_map<std::string, CameraPreferences>;

namespace camera_preferences
{
    std::filesystem::path settingsPath();
    nlohmann::json deviceToJson(const CameraDevice &device);
    nlohmann::json robotToCameraToJson(const Transform3d &transform);
    Transform3d robotToCameraFromJson(const nlohmann::json &value,
                                      const Transform3d &current = Transform3d());
    nlohmann::json poseToJson(const Pose3d &pose);
    void load(const std::filesystem::path &path, CameraPreferencesMap &preferences);
    void readDocument(const nlohmann::json &document, CameraPreferencesMap &preferences);
    bool save(const std::filesystem::path &path, const CameraPreferencesMap &preferences);
    CameraSettings makeCameraSettings(const CameraPreferences &saved);
    void readCameraSettings(const nlohmann::json &settings, CameraPreferences &next);
}
