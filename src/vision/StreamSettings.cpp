#include "vision/StreamSettings.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <opencv2/imgproc.hpp>

std::vector<StreamSize> streamResolutions(int width, int height)
{
    if (width <= 0 || height <= 0)
        return {};
    std::vector<StreamSize> result;
    for (int divisor = 1; divisor <= 65536; divisor *= 2)
    {
        const int w = width / divisor, h = height / divisor;
        if (w <= 0 || h <= 0)
            break;
        result.push_back({w, h, divisor});
        if (w <= 320 || h <= 240)
            break;
    }
    if (result.empty())
        result.push_back({width, height, 1});
    return result;
}

std::vector<int> streamFrameRates(int captureFps)
{
    if (captureFps <= 0)
        return {};
    std::vector<int> result;
    for (int fps : {15, 30, 60})
        if (fps <= captureFps)
            result.push_back(fps);
    if (std::find(result.begin(), result.end(), captureFps) == result.end())
        result.push_back(captureFps);
    std::sort(result.begin(), result.end());
    return result;
}

StreamSettings boundedStreamSettings(StreamSettings settings, int width, int height, int captureFps)
{
    settings.orientation = std::clamp(settings.orientation, 0, 3);
    const auto sizes = streamResolutions(width, height);
    if (!sizes.empty() && std::none_of(sizes.begin(), sizes.end(),
        [&](const StreamSize &size) { return size.divisor == settings.resolutionDivisor; }))
        settings.resolutionDivisor = 1;
    const auto rates = streamFrameRates(captureFps);
    if (settings.fps != 0 && !rates.empty() &&
        std::find(rates.begin(), rates.end(), settings.fps) == rates.end())
        settings.fps = 0;
    if (!rates.empty() && settings.fps == rates.back())
        settings.fps = 0;
    return settings;
}

nlohmann::json streamSettingsToJson(const StreamSettings &settings)
{
    return {{"orientation", settings.orientation}, {"resolutionDivisor", settings.resolutionDivisor},
            {"fps", settings.fps}};
}

StreamSettings streamSettingsFromJson(const nlohmann::json &value, const StreamSettings &current)
{
    if (!value.is_object())
        throw std::invalid_argument("Stream settings must be an object");
    auto result = current;
    const auto integer = [&](const char *key, int currentValue, int minimum, int maximum)
    {
        if (!value.contains(key))
            return currentValue;
        const auto &field = value.at(key);
        if (!field.is_number_integer() || field.get<int>() < minimum || field.get<int>() > maximum)
            throw std::invalid_argument(std::string(key) + " is outside the supported range");
        return field.get<int>();
    };
    result.orientation = integer("orientation", result.orientation, 0, 3);
    result.resolutionDivisor = integer("resolutionDivisor", result.resolutionDivisor, 1, 65536);
    if ((result.resolutionDivisor & (result.resolutionDivisor - 1)) != 0)
        throw std::invalid_argument("Stream resolution divisor must be a power of two");
    result.fps = integer("fps", result.fps, 0, 65535);
    return result;
}

bool StreamFrameProcessor::process(const cv::Mat &frame, const StreamSettings &settings, int captureFps,
                                   std::chrono::steady_clock::time_point now, cv::Mat &output)
{
    if (frame.empty())
        return false;
    const auto bounded = boundedStreamSettings(settings, frame.cols, frame.rows, captureFps);
    if (lastSent && bounded == previous && bounded.fps > 0 && bounded.fps < captureFps)
    {
        const double interval = 1.0 / bounded.fps;
        const double elapsed = std::chrono::duration<double>(now - *lastSent).count();
        if (elapsed + 1e-6 < interval)
            return false;
    }
    if (bounded.orientation == 0)
        output = frame;
    else
        cv::rotate(frame, output, bounded.orientation == 1 ? cv::ROTATE_90_CLOCKWISE :
                                  bounded.orientation == 2 ? cv::ROTATE_180 : cv::ROTATE_90_COUNTERCLOCKWISE);
    if (bounded.resolutionDivisor > 1)
    {
        const auto sizes = streamResolutions(frame.cols, frame.rows);
        for (const auto &size : sizes)
            if (size.divisor == bounded.resolutionDivisor)
            {
                cv::Mat resized;
                cv::resize(output, resized, {bounded.orientation % 2 ? size.height : size.width,
                                             bounded.orientation % 2 ? size.width : size.height},
                           0, 0, cv::INTER_AREA);
                output = std::move(resized);
                break;
            }
    }
    lastSent = now;
    previous = bounded;
    return true;
}
