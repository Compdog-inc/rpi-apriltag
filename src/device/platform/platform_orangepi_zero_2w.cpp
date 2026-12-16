#include "device/platform.h"

#include <format>
#include <fstream>
#include <filesystem>
#include <string>

#include <wiringPi.h>

using namespace std::string_literals;

// Orange Pi Zero 2W GPIO pin for the radio switch
// GPIO 37 (wPi 25)
constexpr int RADIO_SWITCH_GPIO_PIN = 25 // wPi number

    namespace platform
{
    std::string getName()
    {
        return "Orange Pi Zero 2W";
    }

    std::vector<CameraDevice> getAvailableCameras()
    {
        return {
            {
                .name = "OV9281 Camera",
                .path = "/dev/video0",

                .supportedModes = {
                    {
                        .format = CameraFormat::MJPEG,
                        .encoding = CameraEncoding::GRAY,
                        .width = 640,
                        .height = 480,
                        .framerate = 120,
                    },
                    {
                        .format = CameraFormat::MJPEG,
                        .encoding = CameraEncoding::GRAY,
                        .width = 640,
                        .height = 480,
                        .framerate = 100,
                    },
                },
                .autoExposureControl = "auto_exposure",
                .exposureControl = "exposure_time_absolute",
                .backlightCompensationControl = "backlight_compensation",
                .brightnessControl = "brightness",
                .gainControl = "gain",
            },
        };
    }

    static std::string cameraFormatToString(CameraFormat format)
    {
        switch (format)
        {
        case CameraFormat::MJPEG:
            return "MJPEG";
        case CameraFormat::YUYV:
            return "YUYV";
        case CameraFormat::GRAY8:
            return "GRAY8";
        default:
            throw std::runtime_error("Unsupported camera format");
        }
    }

    static std::string cameraEncodingToString(CameraEncoding encoding)
    {
        switch (encoding)
        {
        case CameraEncoding::GRAY:
            return "GRAY8";
        case CameraEncoding::BGR:
            return "BGR";
        default:
            throw std::runtime_error("Unsupported camera encoding");
        }
    }

    cv::VideoCapture createVideoCapture(const CameraSettings &settings)
    {
        // Device settings
        std::string pipeline = std::format("v4l2src device={} "
                                           "extra-controls=s,{}={},{}={},{}={},{}={},{}={} ! "
                                           "{},width={},height={},framerate={}/1 ! ",
                                           settings.device.path,
                                           settings.device.autoExposureControl, settings.autoExposure ? 2 : 1,
                                           settings.device.exposureControl, settings.exposure,
                                           settings.device.backlightCompensationControl, static_cast<uint8_t>(settings.backlightCompensation),
                                           settings.device.brightnessControl, settings.brightness,
                                           settings.device.gainControl, settings.gain,
                                           settings.getMode().format == CameraFormat::MJPEG ? "image/jpeg" : std::format("video/x-raw,format={}", cameraFormatToString(settings.getMode().format)),
                                           settings.getMode().width, settings.getMode().height, settings.getMode().framerate);

        // Decoding pipeline
        switch (settings.getMode().format)
        {
        case CameraFormat::MJPEG:
            pipeline +=
                std::format(
                    "jpegdec ! "
                    "videoconvert ! "
                    "video/x-raw,format={} ! ",
                    cameraEncodingToString(settings.getMode().encoding));
            break;
        case CameraFormat::YUYV:
            pipeline +=
                std::format(
                    "videoconvert ! "
                    "video/x-raw,format={} ! ",
                    cameraEncodingToString(settings.getMode().encoding));
            break;
        case CameraFormat::GRAY8:
            // No additional decoding needed for GRAY8 format
            break;
        default:
            throw std::runtime_error("Unsupported camera format");
        }

        // Sink settings
        pipeline += "appsink max-buffers=1 drop=true sync=false"s;

        return cv::VideoCapture(pipeline, cv::CAP_GSTREAMER);
    }

    bool isRadioSwitchEnabled()
    {
        return digitalRead(RADIO_SWITCH_GPIO_PIN) == LOW;
    }

    std::string getMacAddress(const std::string &interface)
    {
        std::ifstream file("/sys/class/net/" + interface + "/address");

        std::string mac;
        if (file.is_open())
        {
            std::getline(file, mac);
        }

        file.close();

        return mac;
    }

    void setupAccessPoint()
    {
        std::string macAddress = getMacAddress("wlan0");
        std::string ssid = std::format("GoatVision-{}", macAddress.substr(12, 2) + macAddress.substr(15, 2) + macAddress.substr(18, 2));
        execl(
            "/usr/bin/create_ap",
            "create_ap",
            "--no-virt",
            "-W", "2",
            "-c", "5",
            "--redirect-to-localhost",
            "--country", "US",
            "--freq-band", "5",
            "--daemon",
            "-n",
            "wlan0",
            ssid.c_str(),
            "goatvision",
            nullptr);

        // setup kill switch gpio
        if (wiringPiSetup() == -1)
        {
            std::cerr << "WiringOP initialization failed\n";
            return;
        }

        pinMode(RADIO_SWITCH_GPIO_PIN, INPUT);
        pullUpDnControl(RADIO_SWITCH_GPIO_PIN, PUD_UP);
    }

    void enableRadio()
    {
        execl(
            "/usr/bin/rfkill",
            "rfkill",
            "unblock",
            "wifi",
            nullptr);
    }

    void disableRadio()
    {
        execl(
            "/usr/bin/rfkill",
            "rfkill",
            "block",
            "wifi",
            nullptr);
    }
}