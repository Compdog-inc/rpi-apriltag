#include "device/platform.h"
#include "logger.h"

#include <format>

using namespace std::string_literals;

namespace platform
{
    std::string getName()
    {
        return "Windows";
    }

    std::vector<CameraDevice> getAvailableCameras()
    {
        return {
            {
                .name = "OV9281 Camera",
                .path = "1",

                .supportedModes = {
                    {
                        .format = CameraFormat::MJPEG,
                        .encoding = CameraEncoding::BGR,
                        .width = 640,
                        .height = 480,
                        .framerate = 120,
                    },
                    {
                        .format = CameraFormat::MJPEG,
                        .encoding = CameraEncoding::BGR,
                        .width = 640,
                        .height = 480,
                        .framerate = 100,
                    },
                },
                .autoExposureControl = "",
                .exposureControl = "",
                .backlightCompensationControl = "",
                .brightnessControl = "",
                .gainControl = "",
            },
        };
    }

    cv::VideoCapture createVideoCapture(const CameraSettings &settings)
    {
        auto logger = Logger::get("Platform");
        logger->trace(std::format("Creating VideoCapture for camera '{}' ({}) with settings: modeIndex={}, autoExposure={}, exposure={}, backlightCompensation={}, brightness={}, gain={}",
                                  settings.device.name, settings.device.path,
                                  settings.modeIndex, settings.autoExposure, settings.exposure,
                                  static_cast<uint8_t>(settings.backlightCompensation), settings.brightness, settings.gain));

        cv::VideoCapture cap = cv::VideoCapture(std::stoi(settings.device.path), cv::CAP_DSHOW);

        switch (settings.getMode().format)
        {
        case CameraFormat::MJPEG:
            logger->trace("Setting VideoCapture FOURCC to MJPG");
            cap.set(cv::CAP_PROP_FOURCC, cv::VideoWriter::fourcc('M', 'J', 'P', 'G'));
            break;
        case CameraFormat::YUYV:
            logger->trace("Setting VideoCapture FOURCC to YUY2");
            cap.set(cv::CAP_PROP_FOURCC, cv::VideoWriter::fourcc('Y', 'U', 'Y', '2'));
            break;
        case CameraFormat::GRAY8:
            logger->trace("Setting VideoCapture FOURCC to GREY");
            cap.set(cv::CAP_PROP_FOURCC, cv::VideoWriter::fourcc('G', 'R', 'E', 'Y'));
            break;
        default:
            throw std::runtime_error("Unsupported camera format");
        }

        logger->trace("Setting FRAME_WIDTH to {}", settings.getMode().width);
        cap.set(cv::CAP_PROP_FRAME_WIDTH, settings.getMode().width);
        logger->trace("Setting FRAME_HEIGHT to {}", settings.getMode().height);
        cap.set(cv::CAP_PROP_FRAME_HEIGHT, settings.getMode().height);
        logger->trace("Setting FPS to {}", settings.getMode().framerate);
        cap.set(cv::CAP_PROP_FPS, settings.getMode().framerate);

        logger->trace("Setting AUTO_EXPOSURE to {}", settings.autoExposure ? 0.75 : 0.25);
        cap.set(cv::CAP_PROP_AUTO_EXPOSURE, settings.autoExposure ? 0.75 : 0.25);
        if (!settings.autoExposure)
        {
            logger->trace("Setting EXPOSURE to {}", settings.exposure);
            cap.set(cv::CAP_PROP_EXPOSURE, settings.exposure);
        }
        logger->trace("Setting BACKLIGHT to {}", static_cast<double>(settings.backlightCompensation));
        cap.set(cv::CAP_PROP_BACKLIGHT, static_cast<double>(settings.backlightCompensation));
        logger->trace("Setting BRIGHTNESS to {}", settings.brightness);
        cap.set(cv::CAP_PROP_BRIGHTNESS, settings.brightness);
        logger->trace("Setting GAIN to {}", settings.gain);
        cap.set(cv::CAP_PROP_GAIN, settings.gain);

        return cap;
    }

    bool isRadioSwitchEnabled()
    {
        // Windows doesn't have a radio switch
        return false;
    }

    void setupAccessPoint()
    {
        // unimplemented
        auto logger = Logger::get("Platform");
        logger->warn("setupAccessPoint is not implemented on Windows");
    }

    void enableRadio()
    {
        // unimplemented
        auto logger = Logger::get("Platform");
        logger->warn("enableRadio is not implemented on Windows");
    }

    void disableRadio()
    {
        // unimplemented
        auto logger = Logger::get("Platform");
        logger->warn("disableRadio is not implemented on Windows");
    }
}