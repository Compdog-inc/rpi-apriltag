#include "device/platform.h"

#include <format>

using namespace std::string_literals;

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
}