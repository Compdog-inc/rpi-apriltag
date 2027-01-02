#pragma once

#include <chrono>
#include <nlohmann/json.hpp>
#include <opencv2/core.hpp>
#include <optional>
#include <string>
#include <vector>

#include "device/camera.h"

class StreamFrameProcessor {
public:
    bool process(const cv::Mat& frame, const CameraSettings& settings, int captureFps,
                 std::chrono::steady_clock::time_point now, cv::Mat& output);

private:
    std::optional<std::chrono::steady_clock::time_point> lastSent;
    CameraSettings previous;
};

CameraSettings boundedStreamSettings(CameraSettings settings, int width, int height, int fps);
