#include "vision/CameraCalibration.h"

#include <cmath>
#include <stdexcept>

nlohmann::json cameraCalibrationToJson(const std::optional<CameraCalibration> &calibration)
{
    if (!calibration)
        return nullptr;
    return {{"fx", calibration->fx}, {"fy", calibration->fy}, {"cx", calibration->cx},
            {"cy", calibration->cy}, {"distortion", calibration->distortion},
            {"width", calibration->width}, {"height", calibration->height}};
}

std::optional<CameraCalibration> cameraCalibrationFromJson(
    const nlohmann::json &value, const std::optional<CameraCalibration> &current)
{
    if (value.is_null())
        return std::nullopt;
    if (!value.is_object())
        throw std::invalid_argument("Calibration must be an object");
    CameraCalibration result = current.value_or(CameraCalibration{});
    const auto number = [&](const char *key, double fallback, bool positive)
    {
        if (!value.contains(key))
            return fallback;
        const auto &field = value.at(key);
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
    if (!value.contains("cx") && !current)
        throw std::invalid_argument("Calibration requires cx");
    if (!value.contains("cy") && !current)
        throw std::invalid_argument("Calibration requires cy");
    if (!value.contains("distortion") && !current)
        throw std::invalid_argument("Calibration requires exactly eight distortion values");
    if (value.contains("distortion"))
    {
        const auto &distortion = value.at("distortion");
        if (!distortion.is_array() || distortion.size() != 8)
            throw std::invalid_argument("Calibration requires exactly eight distortion values");
        for (size_t i = 0; i < result.distortion.size(); ++i)
            if (!distortion[i].is_number() || !std::isfinite(distortion[i].get<double>()))
                throw std::invalid_argument("Distortion values must be finite numbers");
            else
                result.distortion[i] = distortion[i].get<double>();
    }
    if (value.contains("width") || value.contains("height"))
    {
        const int width = value.contains("width")
            ? (value.at("width").is_number_integer() ? value.at("width").get<int>() : -1) : result.width;
        const int height = value.contains("height")
            ? (value.at("height").is_number_integer() ? value.at("height").get<int>() : -1) : result.height;
        if (width < 0 || height < 0)
            throw std::invalid_argument("Calibration resolution must be positive");
        result.width = width;
        result.height = height;
    }
    return result;
}
