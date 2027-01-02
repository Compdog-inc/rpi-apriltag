#include "vision/StreamSettings.h"

#include <algorithm>
#include <cmath>
#include <opencv2/imgproc.hpp>
#include <stdexcept>

bool StreamFrameProcessor::process(const cv::Mat& frame, const CameraSettings& settings,
                                   int captureFps, std::chrono::steady_clock::time_point now,
                                   cv::Mat& output) {
    if (frame.empty()) return false;
    const auto bounded = boundedStreamSettings(settings, frame.cols, frame.rows, captureFps);
    if (lastSent && bounded == previous && bounded.fps > 0 && bounded.fps < captureFps) {
        const double interval = 1.0 / bounded.fps;
        const double elapsed = std::chrono::duration<double>(now - *lastSent).count();
        if (elapsed + 1e-6 < interval) return false;
    }
    if (bounded.orientation == 0)
        output = frame;
    else
        cv::rotate(frame, output,
                   bounded.orientation == 1   ? cv::ROTATE_90_CLOCKWISE
                   : bounded.orientation == 2 ? cv::ROTATE_180
                                              : cv::ROTATE_90_COUNTERCLOCKWISE);
    if (bounded.resolutionDivisor > 1) {
        const auto sizes = streamResolutions(frame.cols, frame.rows);
        for (const auto& size : sizes)
            if (size.divisor == bounded.resolutionDivisor) {
                cv::Mat resized;
                cv::resize(output, resized,
                           {bounded.orientation % 2 ? size.height : size.width,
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
