#pragma once

#include <array>
#include <optional>

#include <nlohmann/json.hpp>

struct CameraCalibration
{
    double fx = 0, fy = 0, cx = 0, cy = 0;
    std::array<double, 8> distortion{};
    int width = 0, height = 0;
};

nlohmann::json cameraCalibrationToJson(const std::optional<CameraCalibration> &calibration);
std::optional<CameraCalibration> cameraCalibrationFromJson(
    const nlohmann::json &value, const std::optional<CameraCalibration> &current = std::nullopt);
