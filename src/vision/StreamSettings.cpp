#include "vision/StreamSettings.h"

#include <algorithm>
#include <cmath>
#include <opencv2/imgproc.hpp>
#include <stdexcept>

CameraSettings boundedStreamSettings(CameraSettings settings, int width, int height, int fps) {
    if (settings.streamResolutionDivisor < 1) settings.streamResolutionDivisor = 1;
    while (settings.streamResolutionDivisor > 1 && (width / settings.streamResolutionDivisor <= 0 ||
                                                    height / settings.streamResolutionDivisor <= 0))
        settings.streamResolutionDivisor /= 2;
    if (fps > 0 && settings.streamFramerate > static_cast<uint32_t>(fps))
        settings.streamFramerate = fps;
    return settings;
}

bool StreamFrameProcessor::process(const cv::Mat& frame, const CameraSettings& settings,
                                   int captureFps, std::chrono::steady_clock::time_point now,
                                   cv::Mat& output) {
    if (frame.empty()) return false;
    const auto bounded = boundedStreamSettings(settings, frame.cols, frame.rows, captureFps);
    if (lastSent && bounded.streamFramerate == previous.streamFramerate &&
        bounded.streamFramerate > 0 &&
        bounded.streamFramerate < static_cast<uint32_t>(captureFps)) {
        const double interval = 1.0 / bounded.streamFramerate;
        const double elapsed = std::chrono::duration<double>(now - *lastSent).count();
        if (elapsed + 1e-6 < interval) return false;
    }
    if (bounded.streamOrientation == StreamOrientation::NORMAL)
        output = frame;
    else
        cv::rotate(frame, output,
                   bounded.streamOrientation == StreamOrientation::CLOCKWISE_90
                       ? cv::ROTATE_90_CLOCKWISE
                   : bounded.streamOrientation == StreamOrientation::FLIPPED_180
                       ? cv::ROTATE_180
                       : cv::ROTATE_90_COUNTERCLOCKWISE);
    if (bounded.streamResolutionDivisor > 1) {
        cv::Mat resized;
        cv::resize(output, resized,
                   {std::max(1, output.cols / static_cast<int>(bounded.streamResolutionDivisor)),
                    std::max(1, output.rows / static_cast<int>(bounded.streamResolutionDivisor))},
                   0, 0, cv::INTER_AREA);
        output = std::move(resized);
    }
    lastSent = now;
    previous = bounded;
    return true;
}
