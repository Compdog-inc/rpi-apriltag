#include <cassert>
#include <chrono>
#include <opencv2/core.hpp>

#include "vision/CameraCalibration.h"
#include "vision/CameraContrast.h"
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
    cv::Mat contrast(1, 1, CV_8UC3, cv::Scalar(10, 100, 200));
    auto* original = contrast.data;
    applyCameraContrast(contrast, 1.0);
    assert(contrast.data == original && contrast.at<cv::Vec3b>(0, 0) == cv::Vec3b(10, 100, 200));
    applyCameraContrast(contrast, 2.0);
    const auto high = contrast.at<cv::Vec3b>(0, 0);
    assert(high[0] == 0 && high[1] >= 72 && high[1] <= 73 && high[2] == 255);
    applyCameraContrast(contrast, 0.0);
    assert(contrast.at<cv::Vec3b>(0, 0) == cv::Vec3b(128, 128, 128));
    cv::Mat low(1, 1, CV_8UC3, cv::Scalar(0, 128, 255));
    applyCameraContrast(low, 0.5);
    const auto lowValue = low.at<cv::Vec3b>(0, 0);
    assert(lowValue[0] >= 63 && lowValue[0] <= 64 && lowValue[1] >= 127 && lowValue[1] <= 128 &&
           lowValue[2] >= 191 && lowValue[2] <= 192);
    cv::Mat gray(1, 1, CV_8UC1, cv::Scalar(0));
    applyCameraContrast(gray, 0.0);
    assert(gray.at<uint8_t>(0, 0) == 128);
    cv::Mat maximum(1, 1, CV_8UC1, cv::Scalar(200));
    applyCameraContrast(maximum, 7.0);
    assert(maximum.at<uint8_t>(0, 0) == 255);
}
