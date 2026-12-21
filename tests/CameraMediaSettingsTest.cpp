#include "vision/CameraCalibration.h"
#include "vision/StreamSettings.h"

#include <cassert>
#include <chrono>
#include <opencv2/core.hpp>

int main()
{
    const auto calibration = cameraCalibrationFromJson({
        {"fx", 500}, {"fy", 501}, {"cx", 320}, {"cy", 240},
        {"distortion", {0, 0, 0, 0, 0, 0, 0, 0}}});
    assert(calibration && calibration->fx == 500 && cameraCalibrationToJson(calibration)["fy"] == 501);
    assert(!cameraCalibrationFromJson(nullptr));
    try { cameraCalibrationFromJson({{"fx", 0}}); assert(false); }
    catch (const std::exception &) {}
    const auto wide = streamResolutions(1280, 720);
    assert(wide.size() == 3 && wide.back().width == 320 && wide.back().height == 180);
    assert(streamResolutions(640, 480).size() == 2);
    assert(streamResolutions(320, 240).size() == 1);
    assert(streamResolutions(320, 180).size() == 1);
    assert(streamResolutions(160, 120).size() == 1);
    const auto odd = streamResolutions(800, 600);
    assert(odd.size() == 3 && odd.back().width == 200 && odd.back().height == 150);
    assert(streamFrameRates(24) == std::vector<int>({15, 24}));
    assert(streamFrameRates(60) == std::vector<int>({15, 30, 60}));
    assert(boundedStreamSettings({0, 4, 60}, 640, 480, 24) == StreamSettings({0, 1, 0}));
    const auto start = std::chrono::steady_clock::time_point{};
    cv::Mat frame(480, 640, CV_8UC3, cv::Scalar(3, 4, 5)), out;
    StreamFrameProcessor processor;
    assert(processor.process(frame, {1, 2, 15}, 30, start, out));
    assert(out.cols == 240 && out.rows == 320 && out.at<cv::Vec3b>(0, 0) == cv::Vec3b(3, 4, 5));
    assert(!processor.process(frame, {1, 2, 15}, 30, start + std::chrono::milliseconds(20), out));
    assert(processor.process(frame, {1, 2, 15}, 30, start + std::chrono::milliseconds(70), out));
    assert(processor.process(frame, {2, 1, 0}, 30, start + std::chrono::milliseconds(75), out));
    assert(out.cols == 640 && out.rows == 480);
}
