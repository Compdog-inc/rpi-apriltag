#include "control/CameraPreferences.h"
#include "control/CameraIdentityPersistence.h"
#include "control/SettingsValidation.h"
#include "math/geometry/Pose3d.h"

#include "logger.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace camera_preferences
{
    std::filesystem::path settingsPath()
    {
#ifdef _WIN32
        const char *base = std::getenv("LOCALAPPDATA");
        return std::filesystem::path(base != nullptr ? base : ".") / "GoatVision" / "cameras.json";
#else
        const char *home = std::getenv("HOME");
        return std::filesystem::path(home != nullptr ? home : ".") / ".config" / "goatvision" / "cameras.json";
#endif
    }

    CameraMode modeFromJson(const nlohmann::json &mode)
    {
        const std::string format = mode.at("format").get<std::string>();
        const std::string encoding = mode.value("encoding", format == "GRAY8" ? "GRAY" : "BGR");
        CameraFormat cameraFormat;
        if (format == "MJPEG")
            cameraFormat = CameraFormat::MJPEG;
        else if (format == "YUYV")
            cameraFormat = CameraFormat::YUYV;
        else if (format == "GRAY8")
            cameraFormat = CameraFormat::GRAY8;
        else
            throw std::invalid_argument("Unsupported saved camera format");

        return {
            .format = cameraFormat,
            .encoding = encoding == "GRAY" ? CameraEncoding::GRAY : CameraEncoding::BGR,
            .width = mode.at("width").get<uint16_t>(),
            .height = mode.at("height").get<uint16_t>(),
            .framerate = mode.at("framerate").get<uint16_t>(),
        };
    }

    nlohmann::json deviceToJson(const CameraDevice &device)
    {
        nlohmann::json modes = nlohmann::json::array();
        for (const CameraMode &mode : device.supportedModes)
        {
            modes.push_back({
                {"format", mode.format == CameraFormat::MJPEG ? "MJPEG" : mode.format == CameraFormat::YUYV ? "YUYV"
                                                                                                            : "GRAY8"},
                {"encoding", mode.encoding == CameraEncoding::GRAY ? "GRAY" : "BGR"},
                {"width", mode.width},
                {"height", mode.height},
                {"framerate", mode.framerate},
            });
        }
        return {
            {"id", device.id},
            {"name", device.name},
            {"path", device.path},
            {"modes", std::move(modes)},
            {"controlRanges", cameraControlRangesToJson(device.controlRanges)},
        };
    }

    CameraDevice deviceFromJson(const nlohmann::json &value)
    {
        CameraDevice device{
            .name = value.at("name").get<std::string>(),
            .path = value.at("path").get<std::string>(),
            .id = value.at("id").get<std::string>(),
            .supportedModes = {},
            .autoExposureControl = "",
            .exposureControl = "",
            .backlightCompensationControl = "",
            .brightnessControl = "",
            .gainControl = "",
            .controlRanges = {},
        };
        for (const nlohmann::json &mode : value.at("modes"))
            device.supportedModes.push_back(modeFromJson(mode));
        if (value.contains("controlRanges"))
            device.controlRanges = cameraControlRangesFromJson(value.at("controlRanges"));
        return device;
    }

    nlohmann::json robotToCameraToJson(const Transform3d &transform)
    {
        const Translation3d translation = transform.getTranslation();
        const Rotation3d rotation = transform.getRotation();
        return {
            {"x", translation.getX().to<double>()},
            {"y", translation.getY().to<double>()},
            {"z", translation.getZ().to<double>()},
            {"roll", rotation.x().to<double>()},
            {"pitch", rotation.y().to<double>()},
            {"yaw", rotation.z().to<double>()},
        };
    }

    Transform3d robotToCameraFromJson(const nlohmann::json &value,
                                      const Transform3d &current)
    {
        if (!value.is_object())
            throw std::invalid_argument("robotToCamera must be an object");
        const Translation3d currentTranslation = current.getTranslation();
        const Rotation3d currentRotation = current.getRotation();
        const double x = readNumber(value, "x", currentTranslation.getX().to<double>(), -10.0, 10.0);
        const double y = readNumber(value, "y", currentTranslation.getY().to<double>(), -10.0, 10.0);
        const double z = readNumber(value, "z", currentTranslation.getZ().to<double>(), -10.0, 10.0);
        const double roll = readNumber(value, "roll", currentRotation.x().to<double>(),
                                       -2.0 * std::numbers::pi, 2.0 * std::numbers::pi);
        const double pitch = readNumber(value, "pitch", currentRotation.y().to<double>(),
                                        -2.0 * std::numbers::pi, 2.0 * std::numbers::pi);
        const double yaw = readNumber(value, "yaw", currentRotation.z().to<double>(),
                                      -2.0 * std::numbers::pi, 2.0 * std::numbers::pi);
        return Transform3d(
            Translation3d(units::length::meter_t(x), units::length::meter_t(y),
                          units::length::meter_t(z)),
            Rotation3d(units::angle::radian_t(roll), units::angle::radian_t(pitch),
                       units::angle::radian_t(yaw)));
    }

    nlohmann::json poseToJson(const Pose3d &pose)
    {
        const Translation3d translation = pose.getTranslation();
        const Rotation3d rotation = pose.getRotation();
        return {
            {"x", translation.getX().to<double>()},
            {"y", translation.getY().to<double>()},
            {"z", translation.getZ().to<double>()},
            {"roll", rotation.x().to<double>()},
            {"pitch", rotation.y().to<double>()},
            {"yaw", rotation.z().to<double>()},
        };
    }

    void load(const std::filesystem::path &path,
              std::unordered_map<std::string, CameraPreferences> &preferences)
    {
        auto logger = Logger::get("CameraPreferences");

        logger->debug("Loading camera preferences from: {}", path.string());

        if (!std::filesystem::exists(path))
        {
            logger->warn("Camera preferences file does not exist: {}", path.string());
            return;
        }

        try
        {
            std::ifstream input(path);
            const nlohmann::json document = nlohmann::json::parse(input);
            readDocument(document, preferences);
        }
        catch (const std::exception &error)
        {
            logger->error("Unable to load camera settings from '{}': {}", path.string(), error.what());
            preferences.clear();
        }
    }

    void readDocument(const nlohmann::json &document, CameraPreferencesMap &preferences)
    {
            if (!document.is_object() || !document.contains("cameras") || !document["cameras"].is_array())
                throw std::runtime_error("Saved settings do not contain a camera list");

            for (const nlohmann::json &item : document["cameras"])
            {
                CameraPreferences saved;
                saved.device = deviceFromJson(item.at("device"));
                saved.physicalId = cameraPhysicalIdFromJson(item, saved.device.id);
                saved.displayName = savedCameraDisplayName(item);
                saved.configured = true;
                saved.active = item.value("active", false);
                const nlohmann::json camera = item.value("settings", nlohmann::json::object());
                saved.modeIndex = camera.value("modeIndex", uint8_t{0});
                saved.autoExposure = camera.value("autoExposure", true);
                saved.exposure = camera.value("exposure", int32_t{-9});
                saved.brightness = camera.value("brightness", int32_t{0});
                saved.gain = camera.value("gain", int32_t{0});
                saved.backlightCompensation = static_cast<BacklightCompensation>(
                    camera.value("backlightCompensation", uint8_t{0}));
                if (camera.contains("robotToCamera"))
                    saved.robotToCamera = robotToCameraFromJson(camera.at("robotToCamera"));
                if (camera.contains("calibration"))
                    saved.calibration = cameraCalibrationFromJson(camera.at("calibration"));
                if (camera.contains("stream"))
                    saved.stream = streamSettingsFromJson(camera.at("stream"), saved.stream);
                if (!saved.device.supportedModes.empty() && saved.modeIndex < saved.device.supportedModes.size())
                {
                    const auto mode = makeCameraSettings(saved).getMode();
                    saved.stream = boundedStreamSettings(saved.stream, mode.width, mode.height, mode.framerate);
                    if (saved.calibration && !saved.calibration->width && !saved.calibration->height)
                    {
                        saved.calibration->width = mode.width;
                        saved.calibration->height = mode.height;
                    }
                }

                const nlohmann::json detection = item.value("detection", nlohmann::json::object());
                saved.detection.decimate = detection.value("decimate", 1.0);
                saved.detection.blur = detection.value("blur", 0.0);
                saved.detection.threads = detection.value("threads", uint8_t{4});
                saved.detection.decisionMargin = detection.value("decisionMargin", 30.0);
                saved.detection.refineEdges = detection.value("refineEdges", true);
                saved.detection.poseEstimation = saved.calibration && detection.value("poseEstimation", false);
                saved.detection.snapRobotPoseToFloor = detection.value("snapRobotPoseToFloor", false);
                saved.detection.alwaysUseSingleTagPoseEstimation =
                    detection.value("alwaysUseSingleTagPoseEstimation", false);
                saved.detection.singleTagPoseAlgorithm =
                    detection.value("singleTagPoseAlgorithm", std::string{"closestToFloor"});
                if (detection.contains("tagIds") && detection["tagIds"].is_array())
                {
                    for (const nlohmann::json &tagId : detection["tagIds"])
                    {
                        const int value = tagId.get<int>();
                        if (value >= 0 && value <= 255)
                            saved.tagIds.insert(static_cast<uint8_t>(value));
                    }
                }
                preferences[saved.device.id] = std::move(saved);
            }
    }

    bool save(const std::filesystem::path &path,
              const std::unordered_map<std::string, CameraPreferences> &preferences)
    {
        auto logger = Logger::get("CameraPreferences");

        logger->trace("Saving camera preferences to: {}", path.string());

        try
        {
            std::vector<std::string> ids;
            ids.reserve(preferences.size());
            for (const auto &[id, saved] : preferences)
                if (saved.configured)
                    ids.push_back(id);
            std::sort(ids.begin(), ids.end());
            std::filesystem::create_directories(path.parent_path());

            nlohmann::json cameras = nlohmann::json::array();
            for (const std::string &id : ids)
            {
                const CameraPreferences &saved = preferences.at(id);
                const CameraSettings cameraSettings{
                    .device = saved.device,
                    .modeIndex = saved.modeIndex,
                    .autoExposure = saved.autoExposure,
                    .exposure = saved.exposure,
                    .backlightCompensation = saved.backlightCompensation,
                    .brightness = saved.brightness,
                    .gain = saved.gain,
                };
                nlohmann::json detection{
                    {"tagIds", std::vector<uint8_t>(saved.tagIds.begin(), saved.tagIds.end())},
                    {"decimate", saved.detection.decimate},
                    {"blur", saved.detection.blur},
                    {"threads", saved.detection.threads},
                    {"decisionMargin", saved.detection.decisionMargin},
                    {"refineEdges", saved.detection.refineEdges},
                    {"poseEstimation", saved.detection.poseEstimation},
                    {"snapRobotPoseToFloor", saved.detection.snapRobotPoseToFloor},
                    {"alwaysUseSingleTagPoseEstimation", saved.detection.alwaysUseSingleTagPoseEstimation},
                    {"singleTagPoseAlgorithm", saved.detection.singleTagPoseAlgorithm},
                };

                nlohmann::json camera = cameraIdentityToJson(
                    deviceToJson(cameraSettings.device), saved.physicalId, saved.displayName);
                camera.update({
                    {"active", saved.active},
                    {"settings",
                     {
                         {"modeIndex", cameraSettings.modeIndex},
                         {"autoExposure", cameraSettings.autoExposure},
                         {"exposure", cameraSettings.exposure},
                         {"brightness", cameraSettings.brightness},
                         {"gain", cameraSettings.gain},
                         {"backlightCompensation", static_cast<uint8_t>(cameraSettings.backlightCompensation)},
                         {"robotToCamera", robotToCameraToJson(saved.robotToCamera)},
                         {"calibration", cameraCalibrationToJson(saved.calibration)},
                         {"stream", streamSettingsToJson(saved.stream)},
                     }},
                    {"detection", detection},
                });
                cameras.push_back(std::move(camera));
            }

            const std::filesystem::path temporaryPath = path.string() + ".tmp";
            {
                std::ofstream output(temporaryPath, std::ios::trunc);
                if (!output)
                    throw std::runtime_error("Unable to open temporary settings file");
                output << nlohmann::json{{"version", 1}, {"cameras", std::move(cameras)}}.dump(2);
                output.flush();
                if (!output)
                    throw std::runtime_error("Unable to write camera settings");
            }
            std::error_code error;
            std::filesystem::rename(temporaryPath, path, error);
            if (error)
            {
                std::filesystem::remove(path, error);
                error.clear();
                std::filesystem::rename(temporaryPath, path, error);
            }
            if (error)
                throw std::filesystem::filesystem_error("Unable to replace camera settings", temporaryPath, path, error);
            return true;
        }
        catch (const std::exception &error)
        {
            logger->error("Unable to save camera settings to '{}': {}", path.string(), error.what());
            return false;
        }
    }

    CameraSettings makeCameraSettings(const CameraPreferences &saved)
    {
        const uint8_t modeIndex = saved.device.supportedModes.empty()
                                      ? 0
                                      : std::min<uint8_t>(
                                            saved.modeIndex,
                                            static_cast<uint8_t>(saved.device.supportedModes.size() - 1));
        return {
            .device = saved.device,
            .modeIndex = modeIndex,
            .autoExposure = saved.autoExposure,
            .exposure = saved.exposure,
            .backlightCompensation = saved.backlightCompensation,
            .brightness = saved.brightness,
            .gain = saved.gain,
        };
    }

    void readCameraSettings(const nlohmann::json &settings, CameraPreferences &next)
    {
        if (!settings.is_object())
            throw std::invalid_argument("camera settings must be an object");
        const int maxMode = next.device.supportedModes.empty()
                                ? 255
                                : static_cast<int>(next.device.supportedModes.size() - 1);
        next.modeIndex = static_cast<uint8_t>(readInteger(settings, "modeIndex", next.modeIndex, 0, std::min(maxMode, 255)));
        next.autoExposure = readBoolean(settings, "autoExposure", next.autoExposure);
        const auto &ranges = next.device.controlRanges;
        next.exposure = readInteger(settings, "exposure", next.exposure,
            ranges.exposure ? ranges.exposure->minimum : -32768, ranges.exposure ? ranges.exposure->maximum : 32767);
        next.brightness = readInteger(settings, "brightness", next.brightness,
            ranges.brightness ? ranges.brightness->minimum : -32768, ranges.brightness ? ranges.brightness->maximum : 32767);
        next.gain = readInteger(settings, "gain", next.gain,
            ranges.gain ? ranges.gain->minimum : -32768, ranges.gain ? ranges.gain->maximum : 32767);
        next.backlightCompensation = static_cast<BacklightCompensation>(
            readInteger(settings, "backlightCompensation", static_cast<int>(next.backlightCompensation),
                ranges.backlightCompensation ? ranges.backlightCompensation->minimum : 0,
                ranges.backlightCompensation ? ranges.backlightCompensation->maximum : 2));
        if (settings.contains("robotToCamera"))
            next.robotToCamera = robotToCameraFromJson(settings.at("robotToCamera"), next.robotToCamera);
        if (settings.contains("calibration"))
        {
            next.calibration = cameraCalibrationFromJson(settings.at("calibration"), next.calibration);
            if (next.calibration && !next.calibration->width && !next.calibration->height &&
                !next.device.supportedModes.empty() && next.modeIndex < next.device.supportedModes.size())
            {
                const auto mode = makeCameraSettings(next).getMode();
                next.calibration->width = mode.width;
                next.calibration->height = mode.height;
            }
        }
        if (settings.contains("stream"))
            next.stream = streamSettingsFromJson(settings.at("stream"), next.stream);
        if (!next.device.supportedModes.empty() && next.modeIndex < next.device.supportedModes.size())
        {
            const auto mode = makeCameraSettings(next).getMode();
            next.stream = boundedStreamSettings(next.stream, mode.width, mode.height, mode.framerate);
        }
    }

}
