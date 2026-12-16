#pragma once

#include <string>
#include <vector>
#include <opencv2/opencv.hpp>

#include "camera.h"

namespace platform
{
    std::string getName();

    std::vector<CameraDevice> getAvailableCameras();
    cv::VideoCapture createVideoCapture(const CameraSettings &settings);

    bool isRadioSwitchEnabled();
    void setupAccessPoint();
    void enableRadio();
    void disableRadio();
}