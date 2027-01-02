#include <cassert>
#include <chrono>
#include <opencv2/core.hpp>

#include "vision/CameraCalibration.h"
#include "vision/StreamSettings.h"

int main() {
    const auto calibrations = cameraCalibrationsFromJson(
        nlohmann::json::array({{{"fx", 500},
                                {"fy", 501},
                                {"cx", 320},
                                {"cy", 240},
                                {"distortion", {0, 0, 0, 0, 0, 0, 0, 0}}}}));
    assert(calibrations.size() == 1 && calibrations.begin()->fx == 500 &&
           cameraCalibrationsToJson(calibrations)[0]["fy"] == 501);
    assert(cameraCalibrationsFromJson(nullptr).empty());
    try {
        cameraCalibrationsFromJson(nlohmann::json::array({{{"fx", 0}}}));
        assert(false);
    } catch (const std::exception&) {
    }
    CameraSettings settings;
    settings.streamOrientation = StreamOrientation::CLOCKWISE_90;
    settings.streamResolutionDivisor = 2;
    settings.streamFramerate = 15;
    const auto bounded = boundedStreamSettings(settings, 640, 480, 24);
    assert(bounded.streamFramerate == 15);
    const auto start = std::chrono::steady_clock::time_point{};
    cv::Mat frame(480, 640, CV_8UC3, cv::Scalar(3, 4, 5)), out;
    StreamFrameProcessor processor;
    assert(processor.process(frame, settings, 30, start, out));
    assert(out.cols == 240 && out.rows == 320 && out.at<cv::Vec3b>(0, 0) == cv::Vec3b(3, 4, 5));
    assert(!processor.process(frame, settings, 30, start + std::chrono::milliseconds(20), out));
    assert(processor.process(frame, settings, 30, start + std::chrono::milliseconds(70), out));
    settings.streamOrientation = StreamOrientation::FLIPPED_180;
    settings.streamResolutionDivisor = 1;
    settings.streamFramerate = 0;
    assert(processor.process(frame, settings, 30, start + std::chrono::milliseconds(75), out));
    assert(out.cols == 640 && out.rows == 480);
}
