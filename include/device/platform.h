#pragma once

#include <string>
#include <vector>
#include <optional>
#include <opencv2/opencv.hpp>

#include "camera.h"

namespace platform
{
    struct SystemTelemetry
    {
        std::string imageVersion;
        std::string hardwareModel;
        std::string gpuAcceleration;
        std::string ipAddress;
        std::optional<double> diskUsagePercent;
        std::optional<double> cpuUsagePercent;
        std::optional<double> memoryUsagePercent;
        std::optional<double> cpuTemperatureCelsius;
        std::optional<double> networkUsageMbps;
    };

    std::string getName();
    SystemTelemetry getSystemTelemetry();

    std::vector<CameraDevice> getAvailableCameras();
    std::vector<std::string> getAvailableSerialDevices();
    cv::VideoCapture createVideoCapture(const CameraSettings &settings);
    bool applyCameraSettings(cv::VideoCapture &capture,
                             const CameraSettings &current,
                             const CameraSettings &updated);
    bool applyAutoExposure(cv::VideoCapture &capture, bool enabled, int32_t exposure);

    bool isRadioSwitchEnabled();
    void setupAccessPoint();
    void enableRadio();
    void disableRadio();
}