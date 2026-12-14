#include "device/camera.h"
#include "device/platform.h"

#include <format>

Camera::Camera(const CameraSettings &settings)
    : settings(settings), cap(platform::createVideoCapture(settings))
{
    width = static_cast<uint16_t>(cap.get(cv::CAP_PROP_FRAME_WIDTH));
    height = static_cast<uint16_t>(cap.get(cv::CAP_PROP_FRAME_HEIGHT));

    printf(std::format("Camera '{}' ({}) initialized with {}x{} {:.2f} fps\n",
                       settings.device.name, settings.device.path,
                       width, height,
                       cap.get(cv::CAP_PROP_FPS))
               .c_str());
}

bool Camera::isOpened() const
{
    return cap.isOpened();
}

bool Camera::grabFrame()
{
    if (!cap.isOpened())
        return false;

    retrieved = false;

    grabbed = cap.grab();
    return grabbed;
}

cv::Mat &Camera::getGrayFrame()
{
    if (!grabbed)
        throw std::runtime_error("Frame not grabbed");

    if (!retrieved)
    {
        bool success = false;
        switch (settings.getMode().encoding)
        {
        case CameraEncoding::GRAY:
            success = cap.retrieve(grayFrame);
            break;
        case CameraEncoding::BGR:
            success = cap.retrieve(bgrFrame);
            break;
        default:
            throw std::runtime_error("Unsupported camera encoding");
        }

        if (!success)
            throw std::runtime_error("Failed to retrieve frame");

        retrieved = true;
    }

    switch (settings.getMode().encoding)
    {
    case CameraEncoding::BGR:
        cv::cvtColor(bgrFrame, grayFrame, cv::COLOR_BGR2GRAY);
        break;
    case CameraEncoding::GRAY:
        // No conversion needed
        break;
    default:
        throw std::runtime_error("Unsupported camera encoding");
    }

    return grayFrame;
}

cv::Mat &Camera::getBgrFrame()
{
    if (!grabbed)
        throw std::runtime_error("Frame not grabbed");

    if (!retrieved)
    {
        bool success = false;
        switch (settings.getMode().encoding)
        {
        case CameraEncoding::GRAY:
            success = cap.retrieve(grayFrame);
            break;
        case CameraEncoding::BGR:
            success = cap.retrieve(bgrFrame);
            break;
        default:
            throw std::runtime_error("Unsupported camera encoding");
        }

        if (!success)
            throw std::runtime_error("Failed to retrieve frame");

        retrieved = true;
    }

    switch (settings.getMode().encoding)
    {
    case CameraEncoding::GRAY:
        cv::cvtColor(grayFrame, bgrFrame, cv::COLOR_GRAY2BGR);
        break;
    case CameraEncoding::BGR:
        // No conversion needed
        break;
    default:
        throw std::runtime_error("Unsupported camera encoding");
    }

    return bgrFrame;
}

CameraSettings &Camera::getSettings()
{
    return settings;
}