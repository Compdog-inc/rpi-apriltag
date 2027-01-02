#pragma once

#include <memory>
#include <opencv2/opencv.hpp>
#include <optional>
#include <string>
#include <vector>

#include "device/CameraControlRanges.h"
#include "device/CameraFrameGrabber.h"
#include "logger.h"

enum class CameraFormat : uint8_t { MJPEG, YUYV, GRAY8 };

enum class CameraEncoding : uint8_t { GRAY, BGR };

enum class BacklightCompensation : uint8_t { OFF = 0, LOW = 1, HIGH = 2 };

enum class StreamOrientation {
    NORMAL,
    CLOCKWISE_90,
    FLIPPED_180,
    COUNTER_CLOCKWISE_90,
};

struct CameraMode {
    CameraFormat format;
    CameraEncoding encoding;
    uint16_t width;
    uint16_t height;
    uint16_t framerate;
    bool operator==(const CameraMode&) const = default;
};

struct CameraDevice {
    std::string name;
    std::string path;
    std::string id;

    bool active = false;

    std::vector<CameraMode> supportedModes;

    std::string autoExposureControl;
    std::string exposureControl;
    std::string backlightCompensationControl;
    std::string brightnessControl;
    std::string gainControl;
    CameraControlRanges controlRanges;
};

struct CameraSettings {
    CameraDevice device;
    std::optional<CameraMode> currentMode;
    bool autoExposure = true;
    int32_t exposure = -9;
    int32_t brightness = 0;
    int32_t gain = 0;
    double contrast = 1.0;
    BacklightCompensation backlightCompensation = BacklightCompensation::OFF;
    StreamOrientation streamOrientation = StreamOrientation::NORMAL;
    uint32_t streamResolutionDivisor = 1;
    uint32_t streamFramerate = 30;
    CameraMode getMode() const {
        return currentMode.value_or(
            CameraMode{CameraFormat::MJPEG, CameraEncoding::BGR, 640, 480, 30});
    }
};

class Camera {
public:
    Camera(const CameraSettings& settings);
    ~Camera() {
        if (capture) capture->frames.stop(capture->worker);
    }
    Camera(Camera&&) = default;
    Camera& operator=(Camera&&) = default;
    Camera(const Camera&) = delete;
    Camera& operator=(const Camera&) = delete;

    bool isOpened() const;

    std::optional<CameraFrame> getNewFrame(std::chrono::milliseconds timeout);
    bool setSettings(const CameraSettings& settings);

    cv::Mat& getGrayFrame();
    cv::Mat& getBgrFrame();

    CameraSettings& getSettings();
    const CameraSettings& getSettings() const;

    uint16_t getWidth() const {
        return width;
    }
    uint16_t getHeight() const {
        return height;
    }

private:
    struct Capture {
        cv::VideoCapture cap;
        CameraFrameGrabber frames;
        std::thread worker;
    };
    void start();
    bool stop();
    bool retrieve();
    CameraSettings settings;
    std::shared_ptr<Capture> capture;

    cv::Mat grayFrame;
    cv::Mat bgrFrame;

    uint16_t width;
    uint16_t height;

    bool retrieved = false;
    bool initialSettingsApplied = false;
    bool initialSettingsWarned = false;

    std::shared_ptr<spdlog::logger> logger = Logger::get("Camera");
};