#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>
#include <opencv2/core.hpp>

struct StreamSettings
{
    int orientation = 0;
    int resolutionDivisor = 1;
    int fps = 0;
    bool operator==(const StreamSettings &) const = default;
};

struct StreamSize { int width; int height; int divisor; };

std::vector<StreamSize> streamResolutions(int width, int height);
std::vector<int> streamFrameRates(int captureFps);
StreamSettings boundedStreamSettings(StreamSettings settings, int width, int height, int captureFps);
nlohmann::json streamSettingsToJson(const StreamSettings &settings);
StreamSettings streamSettingsFromJson(const nlohmann::json &value, const StreamSettings &current);

class StreamFrameProcessor
{
public:
    bool process(const cv::Mat &frame, const StreamSettings &settings, int captureFps,
                 std::chrono::steady_clock::time_point now, cv::Mat &output);

private:
    std::optional<std::chrono::steady_clock::time_point> lastSent;
    StreamSettings previous;
};
