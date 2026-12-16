#include "device/platform.h"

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
        cv::VideoCapture cap = cv::VideoCapture(std::stoi(settings.device.path), cv::CAP_DSHOW);

        switch (settings.getMode().format)
        {
        case CameraFormat::MJPEG:
            cap.set(cv::CAP_PROP_FOURCC, cv::VideoWriter::fourcc('M', 'J', 'P', 'G'));
            break;
        case CameraFormat::YUYV:
            cap.set(cv::CAP_PROP_FOURCC, cv::VideoWriter::fourcc('Y', 'U', 'Y', '2'));
            break;
        case CameraFormat::GRAY8:
            cap.set(cv::CAP_PROP_FOURCC, cv::VideoWriter::fourcc('G', 'R', 'E', 'Y'));
            break;
        default:
            throw std::runtime_error("Unsupported camera format");
        }

        cap.set(cv::CAP_PROP_FRAME_WIDTH, settings.getMode().width);
        cap.set(cv::CAP_PROP_FRAME_HEIGHT, settings.getMode().height);
        cap.set(cv::CAP_PROP_FPS, settings.getMode().framerate);

        cap.set(cv::CAP_PROP_AUTO_EXPOSURE, settings.autoExposure ? 0.75 : 0.25);
        if (!settings.autoExposure)
        {
            cap.set(cv::CAP_PROP_EXPOSURE, settings.exposure);
        }
        cap.set(cv::CAP_PROP_BACKLIGHT, static_cast<double>(settings.backlightCompensation));
        cap.set(cv::CAP_PROP_BRIGHTNESS, settings.brightness);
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
        std::cout << "setupAccessPoint is not implemented on Windows" << std::endl;
    }

    void enableRadio()
    {
        // unimplemented
        std::cout << "enableRadio is not implemented on Windows" << std::endl;
    }

    void disableRadio()
    {
        // unimplemented
        std::cout << "disableRadio is not implemented on Windows" << std::endl;
    }
}