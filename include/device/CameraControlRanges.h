#pragma once

#include <algorithm>
#include <nlohmann/json.hpp>
#include <optional>

struct CameraControlRange {
    int minimum, maximum, step = 1;
    bool operator==(const CameraControlRange&) const = default;
};

struct CameraControlRanges {
    std::optional<CameraControlRange> exposure, brightness, gain, backlightCompensation;
    bool operator==(const CameraControlRanges&) const = default;
    void merge(const CameraControlRanges& next) {
        if (next.exposure) exposure = next.exposure;
        if (next.brightness) brightness = next.brightness;
        if (next.gain) gain = next.gain;
        if (next.backlightCompensation) backlightCompensation = next.backlightCompensation;
    }
};

inline int cameraControlValue(int value, const std::optional<CameraControlRange>& range,
                              int fallbackMin, int fallbackMax) {
    return std::clamp(value, range ? range->minimum : fallbackMin,
                      range ? range->maximum : fallbackMax);
}

inline nlohmann::json cameraControlRangesToJson(const CameraControlRanges& ranges) {
    nlohmann::json result = nlohmann::json::object();
    const auto add = [&](const char* name, const std::optional<CameraControlRange>& range) {
        if (range)
            result[name] = {
                {"minimum", range->minimum}, {"maximum", range->maximum}, {"step", range->step}};
    };
    add("exposure", ranges.exposure);
    add("brightness", ranges.brightness);
    add("gain", ranges.gain);
    add("backlightCompensation", ranges.backlightCompensation);
    return result;
}

inline CameraControlRanges cameraControlRangesFromJson(const nlohmann::json& value) {
    CameraControlRanges result;
    if (!value.is_object()) return result;
    const auto read = [&](const char* name, std::optional<CameraControlRange>& range) {
        if (!value.contains(name) || !value.at(name).is_object()) return;
        const auto& item = value.at(name);
        if (!item.contains("minimum") || !item.contains("maximum") ||
            !item.at("minimum").is_number_integer() || !item.at("maximum").is_number_integer())
            return;
        const int minimum = item.at("minimum").get<int>(), maximum = item.at("maximum").get<int>();
        const int step = item.value("step", 1);
        if (minimum <= maximum && step > 0) range = CameraControlRange{minimum, maximum, step};
    };
    read("exposure", result.exposure);
    read("brightness", result.brightness);
    read("gain", result.gain);
    read("backlightCompensation", result.backlightCompensation);
    return result;
}
