#include "device/camera.h"

#include <utility>

#include "device/platform.h"
#include "vision/CameraContrast.h"

Camera::Camera(const CameraSettings& settings)
    : settings(settings), capture(std::make_shared<Capture>()) {
    capture->cap = platform::createVideoCapture(settings);
    auto& cap = capture->cap;
    const uint16_t actualWidth = static_cast<uint16_t>(cap.get(cv::CAP_PROP_FRAME_WIDTH));
    const uint16_t actualHeight = static_cast<uint16_t>(cap.get(cv::CAP_PROP_FRAME_HEIGHT));
    width = actualWidth > 0 ? actualWidth : settings.getMode().width;
    height = actualHeight > 0 ? actualHeight : settings.getMode().height;

    logger->info("Camera '{}' ({}) initialized with {}x{} {:.2f} fps", settings.device.name,
                 settings.device.path, width, height, cap.get(cv::CAP_PROP_FPS));
    start();
}

bool Camera::isOpened() const {
    return capture && capture->cap.isOpened();
}

bool Camera::setSettings(const CameraSettings& newSettings) {
    if (newSettings.device.path == settings.device.path &&
        newSettings.currentMode == settings.currentMode &&
        newSettings.autoExposure == settings.autoExposure &&
        newSettings.exposure == settings.exposure &&
        newSettings.brightness == settings.brightness && newSettings.gain == settings.gain &&
        newSettings.backlightCompensation == settings.backlightCompensation) {
        settings = newSettings;
        return true;
    }
    const bool replaced = !stop();
    if (replaced) capture = std::make_shared<Capture>();
    auto& cap = capture->cap;
    const bool requiresReopen = newSettings.device.path != settings.device.path ||
                                newSettings.currentMode != settings.currentMode;
    if (!replaced && !requiresReopen && platform::applyCameraSettings(cap, settings, newSettings)) {
        settings = newSettings;
        start();
        return true;
    }

    cap.release();
    cap = platform::createVideoCapture(newSettings);
    if (!cap.isOpened()) {
        logger->error("Unable to apply camera settings; restoring previous settings");
        cap.release();
        cap = platform::createVideoCapture(settings);
        if (!cap.isOpened()) {
            logger->error("Unable to restore the previous camera configuration");
            width = 0;
            height = 0;
        }
        start();
        return false;
    }

    settings = newSettings;
    const uint16_t actualWidth = static_cast<uint16_t>(cap.get(cv::CAP_PROP_FRAME_WIDTH));
    const uint16_t actualHeight = static_cast<uint16_t>(cap.get(cv::CAP_PROP_FRAME_HEIGHT));
    width = actualWidth > 0 ? actualWidth : settings.getMode().width;
    height = actualHeight > 0 ? actualHeight : settings.getMode().height;
    start();
    return true;
}

void Camera::start() {
    if (!capture || !capture->cap.isOpened()) return;
    auto state = capture;
    state->frames.reset();
    const auto autoExposure = settings.autoExposure;
    const auto exposure = settings.exposure;
    const auto cameraName = settings.device.name;
    state->worker = std::thread([state, logger = logger, autoExposure, exposure, cameraName] {
        bool initialSettingsApplied = false;
        bool initialSettingsWarned = false;
        cv::Mat pendingFrame;
        state->frames.run(
            [&] {
                for (int attempt = 0; attempt < 3; ++attempt) {
                    try {
                        if (state->cap.grab()) {
                            if (!state->cap.retrieve(pendingFrame) || pendingFrame.empty())
                                return false;
                            if (!initialSettingsApplied) {
                                initialSettingsApplied =
                                    platform::applyAutoExposure(state->cap, autoExposure, exposure);
                                if (!initialSettingsApplied && !initialSettingsWarned) {
                                    logger->warn(
                                        "Could not reapply auto exposure after the first frame for "
                                        "camera '{}'",
                                        cameraName);
                                    initialSettingsWarned = true;
                                }
                            }
                            return true;
                        }
                    } catch (const cv::Exception& error) {
                        logger->warn("Camera grab attempt {} failed: {}", attempt + 1,
                                     error.what());
                    }
                    if (attempt < 2) std::this_thread::sleep_for(std::chrono::milliseconds(20));
                }
                logger->error("Camera grab failed after three attempts");
                return false;
            },
            [&] {
                std::lock_guard lock(state->frameMutex);
                state->frame = std::move(pendingFrame);
            });
    });
}

bool Camera::stop() {
    return !capture || capture->frames.stop(capture->worker);
}

std::optional<CameraFrame> Camera::getNewFrame(std::chrono::milliseconds timeout) {
    if (!capture) return std::nullopt;
    return capture->frames.getNewFrame(timeout, [this] {
        retrieved = false;
        try {
            if (!retrieve()) return false;
            return true;
        } catch (const cv::Exception& error) {
            logger->error("Camera frame retrieval failed: {}", error.what());
            return false;
        }
    });
}

bool Camera::retrieve() {
    if (retrieved) return true;
    std::lock_guard lock(capture->frameMutex);
    switch (settings.getMode().encoding) {
    case CameraEncoding::GRAY:
        if (capture->frame.empty()) return false;
        capture->frame.copyTo(grayFrame);
        break;
    case CameraEncoding::BGR:
        if (capture->frame.empty()) return false;
        capture->frame.copyTo(bgrFrame);
        break;
    default:
        throw std::runtime_error("Unsupported camera encoding");
    }
    retrieved = true;
    if (retrieved) {
        if (settings.getMode().encoding == CameraEncoding::GRAY)
            applyCameraContrast(grayFrame, settings.contrast);
        else
            applyCameraContrast(bgrFrame, settings.contrast);
    }
    return retrieved;
}

cv::Mat& Camera::getGrayFrame() {
    if (!retrieved) throw std::runtime_error("Frame not retrieved");
    switch (settings.getMode().encoding) {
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

cv::Mat& Camera::getBgrFrame() {
    if (!retrieved) throw std::runtime_error("Frame not retrieved");

    switch (settings.getMode().encoding) {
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

CameraSettings& Camera::getSettings() {
    return settings;
}

const CameraSettings& Camera::getSettings() const {
    return settings;
}