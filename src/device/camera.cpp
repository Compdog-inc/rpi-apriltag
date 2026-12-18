#include "device/camera.h"
#include "device/platform.h"

Camera::Camera(const CameraSettings &settings)
    : settings(settings), cap(platform::createVideoCapture(settings))
{
    const uint16_t actualWidth = static_cast<uint16_t>(cap.get(cv::CAP_PROP_FRAME_WIDTH));
    const uint16_t actualHeight = static_cast<uint16_t>(cap.get(cv::CAP_PROP_FRAME_HEIGHT));
    width = actualWidth > 0 ? actualWidth : settings.getMode().width;
    height = actualHeight > 0 ? actualHeight : settings.getMode().height;

    logger->info("Camera '{}' ({}) initialized with {}x{} {:.2f} fps",
                 settings.device.name, settings.device.path,
                 width, height,
                 cap.get(cv::CAP_PROP_FPS));
}

bool Camera::isOpened() const
{
    return cap.isOpened();
}

bool Camera::setSettings(const CameraSettings &newSettings)
{
    const bool requiresReopen =
        newSettings.device.path != settings.device.path ||
        newSettings.modeIndex != settings.modeIndex;
    if (!requiresReopen && platform::applyCameraSettings(cap, settings, newSettings))
    {
        settings = newSettings;
        return true;
    }

    cap.release();
    cap = platform::createVideoCapture(newSettings);
    if (!cap.isOpened())
    {
        logger->error("Unable to apply camera settings; restoring previous settings");
        cap.release();
        cap = platform::createVideoCapture(settings);
        if (!cap.isOpened())
        {
            logger->error("Unable to restore the previous camera configuration");
            width = 0;
            height = 0;
        }
        return false;
    }

    settings = newSettings;
    const uint16_t actualWidth = static_cast<uint16_t>(cap.get(cv::CAP_PROP_FRAME_WIDTH));
    const uint16_t actualHeight = static_cast<uint16_t>(cap.get(cv::CAP_PROP_FRAME_HEIGHT));
    width = actualWidth > 0 ? actualWidth : settings.getMode().width;
    height = actualHeight > 0 ? actualHeight : settings.getMode().height;
    return true;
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

const CameraSettings &Camera::getSettings() const
{
    return settings;
}