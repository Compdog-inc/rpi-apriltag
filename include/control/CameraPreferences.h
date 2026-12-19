#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include <nlohmann/json.hpp>

#include "vision/CalibratedCamera.h"

struct CameraPreferences
{
    CameraDevice device;
    std::string physicalId;
    std::string displayName;
    bool configured = false;
    bool active = false;
    Transform3d robotToCamera;
    uint8_t modeIndex = 0;
    bool autoExposure = true;
    int16_t exposure = -9;
    int16_t brightness = 0;
    int16_t gain = 0;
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
    void load(const std::filesystem::path &path, CameraPreferencesMap &preferences,
              const std::shared_ptr<spdlog::logger> &logger);
    bool save(const std::filesystem::path &path, const CameraPreferencesMap &preferences,
              const std::shared_ptr<spdlog::logger> &logger);
    CameraSettings makeCameraSettings(const CameraPreferences &saved);
    void readCameraSettings(const nlohmann::json &settings, CameraPreferences &next);
}
