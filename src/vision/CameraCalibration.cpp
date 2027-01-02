#include "vision/CameraCalibration.h"

#include <cmath>
#include <stdexcept>

nlohmann::json cameraCalibrationsToJson(
    const std::unordered_set<CameraCalibration, CameraCalibrationHash>& calibrations) {
    nlohmann::json result = nlohmann::json::array();
    for (const auto& calibration : calibrations) {
        result.push_back({{"fx", calibration.fx},
                          {"fy", calibration.fy},
                          {"cx", calibration.cx},
                          {"cy", calibration.cy},
                          {"distortion", calibration.distortion},
                          {"width", calibration.width},
                          {"height", calibration.height}});
    }
    return result;
}

std::unordered_set<CameraCalibration, CameraCalibrationHash> cameraCalibrationsFromJson(
    const nlohmann::json& value) {
    if (value.is_null()) return {};
    if (!value.is_array()) throw std::invalid_argument("Calibrations must be an array");
    std::unordered_set<CameraCalibration, CameraCalibrationHash> resultSet;
    for (const auto& item : value) {
        if (!item.is_object()) throw std::invalid_argument("Calibration must be an object");
        CameraCalibration result;
        const auto number = [&](const char* key, double fallback, bool positive) {
            if (!item.contains(key)) return fallback;
            const auto& field = item.at(key);
            if (!field.is_number())
                throw std::invalid_argument(std::string(key) + " must be a number");
            const double parsed = field.get<double>();
            if (!std::isfinite(parsed) || (positive ? parsed <= 0 : std::abs(parsed) > 1e12))
                throw std::invalid_argument(std::string(key) + " is outside the supported range");
            return parsed;
        };
        result.fx = number("fx", result.fx, true);
        result.fy = number("fy", result.fy, true);
        result.cx = number("cx", result.cx, false);
        result.cy = number("cy", result.cy, false);
        if (result.fx <= 0 || result.fy <= 0)
            throw std::invalid_argument("Calibration requires positive fx and fy");
        if (!item.contains("cx")) throw std::invalid_argument("Calibration requires cx");
        if (!item.contains("cy")) throw std::invalid_argument("Calibration requires cy");
        if (!item.contains("distortion"))
            throw std::invalid_argument("Calibration requires exactly eight distortion values");
        if (item.contains("distortion")) {
            const auto& distortion = item.at("distortion");
            if (!distortion.is_array() || distortion.size() != 8)
                throw std::invalid_argument("Calibration requires exactly eight distortion values");
            for (size_t i = 0; i < result.distortion.size(); ++i)
                if (!distortion[i].is_number() || !std::isfinite(distortion[i].get<double>()))
                    throw std::invalid_argument("Distortion values must be finite numbers");
                else
                    result.distortion[i] = distortion[i].get<double>();
        }
        if (item.contains("width") || item.contains("height")) {
            const int width =
                item.contains("width")
                    ? (item.at("width").is_number_integer() ? item.at("width").get<int>() : -1)
                    : result.width;
            const int height =
                item.contains("height")
                    ? (item.at("height").is_number_integer() ? item.at("height").get<int>() : -1)
                    : result.height;
            if (width < 0 || height < 0)
                throw std::invalid_argument("Calibration resolution must be positive");
            result.width = width;
            result.height = height;
        }

        resultSet.insert(result);
    }

    return resultSet;
}
