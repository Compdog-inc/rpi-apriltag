#pragma once

#include <array>
#include <nlohmann/json.hpp>
#include <unordered_set>

struct CameraCalibration {
    double fx = 0, fy = 0, cx = 0, cy = 0;
    std::array<double, 8> distortion{};
    int width = 0, height = 0;
    bool operator==(const CameraCalibration&) const = default;
};

struct CameraCalibrationHash {
    template <class T>
    std::size_t operator()(const T& calibration) const {
        std::size_t h = 0;
        h ^= std::hash<double>()(calibration.fx) + 0x9e3779b9 + (h << 6) + (h >> 2);
        h ^= std::hash<double>()(calibration.fy) + 0x9e3779b9 + (h << 6) + (h >> 2);
        h ^= std::hash<double>()(calibration.cx) + 0x9e3779b9 + (h << 6) + (h >> 2);
        h ^= std::hash<double>()(calibration.cy) + 0x9e3779b9 + (h << 6) + (h >> 2);
        for (const auto& d : calibration.distortion) {
            h ^= std::hash<double>()(d) + 0x9e3779b9 + (h << 6) + (h >> 2);
        }
        h ^= std::hash<int>()(calibration.width) + 0x9e3779b9 + (h << 6) + (h >> 2);
        h ^= std::hash<int>()(calibration.height) + 0x9e3779b9 + (h << 6) + (h >> 2);
        return h;
    }
};

nlohmann::json cameraCalibrationsToJson(
    const std::unordered_set<CameraCalibration, CameraCalibrationHash>& calibration);
std::unordered_set<CameraCalibration, CameraCalibrationHash> cameraCalibrationsFromJson(
    const nlohmann::json& value);
