#include "control/CameraPreferences.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <numbers>
#include <stdexcept>
#include <vector>

#include "control/CameraIdentityPersistence.h"
#include "control/SettingsValidation.h"
#include "logger.h"
#include "math/geometry/Pose3d.h"

namespace camera_preferences {
    std::filesystem::path settingsPath() {
#ifdef _WIN32
        const char* base = std::getenv("LOCALAPPDATA");
        return std::filesystem::path(base != nullptr ? base : ".") / "GoatVision" / "cameras.json";
#else
        const char* home = std::getenv("HOME");
        return std::filesystem::path(home != nullptr ? home : ".") / ".config" / "goatvision" /
               "cameras.json";
#endif
    }

    CameraMode modeFromJson(const nlohmann::json& mode) {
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

    nlohmann::json modeToJson(const CameraMode& mode) {
        return {{"format", mode.format == CameraFormat::MJPEG  ? "MJPEG"
                           : mode.format == CameraFormat::YUYV ? "YUYV"
                                                               : "GRAY8"},
                {"width", mode.width},
                {"height", mode.height},
                {"framerate", mode.framerate}};
    }

    nlohmann::json cameraSettingsToJson(const CameraSettings& settings) {
        nlohmann::json modes = nlohmann::json::array();
        for (const auto& mode : settings.device.supportedModes)
            modes.push_back(modeToJson(mode));
        return {{"supportedModes", modes},
                {"currentMode", settings.currentMode ? modeToJson(*settings.currentMode)
                                                     : nlohmann::json(nullptr)},
                {"autoExposure", settings.autoExposure},
                {"exposure", settings.exposure},
                {"brightness", settings.brightness},
                {"gain", settings.gain},
                {"contrast", settings.contrast},
                {"backlightCompensation", static_cast<int>(settings.backlightCompensation)},
                {"streamOrientation", static_cast<int>(settings.streamOrientation)},
                {"streamResolutionDivisor", settings.streamResolutionDivisor},
                {"streamFramerate", settings.streamFramerate}};
    }

    nlohmann::json detectionSettingsToJson(const ApriltagDetectorSettings& settings) {
        std::vector<uint8_t> ids(settings.tagFilterIds.begin(), settings.tagFilterIds.end());
        std::sort(ids.begin(), ids.end());
        return {{"tagFamily", settings.tagFamily},
                {"tagFilterIds", ids},
                {"decimate", settings.decimate},
                {"blur", settings.blur},
                {"threads", settings.threads},
                {"decisionMargin", settings.decisionMargin},
                {"refineEdges", settings.refineEdges},
                {"enablePoseEstimation", settings.enablePoseEstimation},
                {"snapRobotPoseToFloor", settings.snapRobotPoseToFloor},
                {"alwaysUseSingleTagPoseEstimation", settings.alwaysUseSingleTagPoseEstimation},
                {"singleTagPoseAlgorithm", static_cast<int>(settings.singleTagPoseAlgorithm)}};
    }

    void readDetectionSettings(const nlohmann::json& settings, ApriltagDetectorSettings& next) {
        ::readDetectionSettings(settings, next, next.tagFilterIds);
    }

    nlohmann::json deviceToJson(const CameraDevice& device) {
        nlohmann::json modes = nlohmann::json::array();
        for (const CameraMode& mode : device.supportedModes) {
            modes.push_back({
                {"format", mode.format == CameraFormat::MJPEG  ? "MJPEG"
                           : mode.format == CameraFormat::YUYV ? "YUYV"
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

    CameraDevice deviceFromJson(const nlohmann::json& value) {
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
        for (const nlohmann::json& mode : value.at("modes"))
            device.supportedModes.push_back(modeFromJson(mode));
        if (value.contains("controlRanges"))
            device.controlRanges = cameraControlRangesFromJson(value.at("controlRanges"));
        return device;
    }

    nlohmann::json robotToCameraToJson(const Transform3d& transform) {
        const Translation3d translation = transform.getTranslation();
        const Rotation3d rotation = transform.getRotation();
        return {
            {"x", translation.getX().to<double>()}, {"y", translation.getY().to<double>()},
            {"z", translation.getZ().to<double>()}, {"roll", rotation.x().to<double>()},
            {"pitch", rotation.y().to<double>()},   {"yaw", rotation.z().to<double>()},
        };
    }

    Transform3d robotToCameraFromJson(const nlohmann::json& value, const Transform3d& current) {
        if (!value.is_object()) throw std::invalid_argument("robotToCamera must be an object");
        const Translation3d currentTranslation = current.getTranslation();
        const Rotation3d currentRotation = current.getRotation();
        const double x =
            readNumber(value, "x", currentTranslation.getX().to<double>(), -10.0, 10.0);
        const double y =
            readNumber(value, "y", currentTranslation.getY().to<double>(), -10.0, 10.0);
        const double z =
            readNumber(value, "z", currentTranslation.getZ().to<double>(), -10.0, 10.0);
        const double roll = readNumber(value, "roll", currentRotation.x().to<double>(),
                                       -2.0 * std::numbers::pi, 2.0 * std::numbers::pi);
        const double pitch = readNumber(value, "pitch", currentRotation.y().to<double>(),
                                        -2.0 * std::numbers::pi, 2.0 * std::numbers::pi);
        const double yaw = readNumber(value, "yaw", currentRotation.z().to<double>(),
                                      -2.0 * std::numbers::pi, 2.0 * std::numbers::pi);
        return Transform3d(Translation3d(units::length::meter_t(x), units::length::meter_t(y),
                                         units::length::meter_t(z)),
                           Rotation3d(units::angle::radian_t(roll), units::angle::radian_t(pitch),
                                      units::angle::radian_t(yaw)));
    }

    nlohmann::json poseToJson(const Pose3d& pose) {
        const Translation3d translation = pose.getTranslation();
        const Rotation3d rotation = pose.getRotation();
        return {
            {"x", translation.getX().to<double>()}, {"y", translation.getY().to<double>()},
            {"z", translation.getZ().to<double>()}, {"roll", rotation.x().to<double>()},
            {"pitch", rotation.y().to<double>()},   {"yaw", rotation.z().to<double>()},
        };
    }

    void load(const std::filesystem::path& path,
              std::unordered_map<std::string, CameraData>& preferences) {
        auto logger = Logger::get("CameraPreferences");

        logger->debug("Loading camera preferences from: {}", path.string());

        if (!std::filesystem::exists(path)) {
            logger->warn("Camera preferences file does not exist: {}", path.string());
            return;
        }

        try {
            std::ifstream input(path);
            const nlohmann::json document = nlohmann::json::parse(input);
            readDocument(document, preferences);
        } catch (const std::exception& error) {
            logger->error("Unable to load camera settings from '{}': {}", path.string(),
                          error.what());
            preferences.clear();
        }
    }

    void readDocument(const nlohmann::json& document, CameraPreferencesMap& preferences) {
        if (!document.is_object() || !document.contains("cameras") ||
            !document["cameras"].is_array())
            throw std::runtime_error("Saved settings do not contain a camera list");

        for (const nlohmann::json& item : document["cameras"]) {
            CameraData saved;
            saved.device = deviceFromJson(item.at("device"));
            saved.physicalId = cameraPhysicalIdFromJson(item, saved.device.id);
            saved.displayName = savedCameraDisplayName(item);
            saved.device.active = item.value("active", false);
            if (!saved.device.active) continue;
            const nlohmann::json camera = item.value("settings", nlohmann::json::object());
            saved.cameraSettings.device = saved.device;
            auto persisted = camera;
            if (persisted.is_object()) {
                const auto clamp = [&](const char* key,
                                       const std::optional<CameraControlRange>& range) {
                    if (range && persisted.contains(key) && persisted.at(key).is_number_integer())
                        persisted[key] = std::clamp(persisted.at(key).get<int>(), range->minimum,
                                                    range->maximum);
                };
                clamp("exposure", saved.device.controlRanges.exposure);
                clamp("brightness", saved.device.controlRanges.brightness);
                clamp("gain", saved.device.controlRanges.gain);
                clamp("backlightCompensation", saved.device.controlRanges.backlightCompensation);
            }
            readCameraSettings(persisted, saved);
            if (item.contains("robotToCamera"))
                saved.robotToCamera = robotToCameraFromJson(item.at("robotToCamera"));
            if (item.contains("calibrations"))
                saved.calibrations = cameraCalibrationsFromJson(item.at("calibrations"));
            const nlohmann::json detection = item.value("detection", nlohmann::json::object());
            readDetectionSettings(detection, saved.detectionSettings);
            if (saved.calibrations.empty()) saved.detectionSettings.enablePoseEstimation = false;
            preferences[saved.device.id] = std::move(saved);
        }
    }

    bool save(const std::filesystem::path& path,
              const std::unordered_map<std::string, CameraData>& preferences) {
        auto logger = Logger::get("CameraPreferences");

        logger->trace("Saving camera preferences to: {}", path.string());

        try {
            std::vector<std::string> ids;
            ids.reserve(preferences.size());
            for (const auto& [id, saved] : preferences)
                if (saved.device.active) ids.push_back(id);
            std::sort(ids.begin(), ids.end());
            std::filesystem::create_directories(path.parent_path());

            nlohmann::json cameras = nlohmann::json::array();
            for (const std::string& id : ids) {
                const CameraData& saved = preferences.at(id);
                nlohmann::json camera = cameraIdentityToJson(deviceToJson(saved.device),
                                                             saved.physicalId, saved.displayName);
                auto settings = cameraSettingsToJson(saved.cameraSettings);
                settings.erase("supportedModes");
                camera.update({
                    {"active", saved.device.active},
                    {"settings", settings},
                    {"robotToCamera", robotToCameraToJson(saved.robotToCamera)},
                    {"calibrations", cameraCalibrationsToJson(saved.calibrations)},
                    {"detection", detectionSettingsToJson(saved.detectionSettings)},
                });
                cameras.push_back(std::move(camera));
            }

            const std::filesystem::path temporaryPath = path.string() + ".tmp";
            {
                std::ofstream output(temporaryPath, std::ios::trunc);
                if (!output) throw std::runtime_error("Unable to open temporary settings file");
                output << nlohmann::json{{"version", 1}, {"cameras", std::move(cameras)}}.dump(2);
                output.flush();
                if (!output) throw std::runtime_error("Unable to write camera settings");
            }
            std::error_code error;
            std::filesystem::rename(temporaryPath, path, error);
            if (error) {
                std::filesystem::remove(path, error);
                error.clear();
                std::filesystem::rename(temporaryPath, path, error);
            }
            if (error)
                throw std::filesystem::filesystem_error("Unable to replace camera settings",
                                                        temporaryPath, path, error);
            return true;
        } catch (const std::exception& error) {
            logger->error("Unable to save camera settings to '{}': {}", path.string(),
                          error.what());
            return false;
        }
    }

    CameraSettings makeCameraSettings(const CameraData& saved) {
        auto result = saved.cameraSettings;
        result.device = saved.device;
        if (!result.currentMode && !saved.device.supportedModes.empty())
            result.currentMode = saved.device.supportedModes.front();
        return result;
    }

    void readCameraSettings(const nlohmann::json& settings, CameraData& next) {
        if (!settings.is_object()) throw std::invalid_argument("camera settings must be an object");
        auto& value = next.cameraSettings;
        value.device = next.device;
        if (settings.contains("currentMode") && !settings.at("currentMode").is_null()) {
            auto mode = modeFromJson(settings.at("currentMode"));
            if (!next.device.supportedModes.empty()) {
                auto it = std::find_if(
                    next.device.supportedModes.begin(), next.device.supportedModes.end(),
                    [&](const CameraMode& supported) {
                        return supported.width == mode.width && supported.height == mode.height &&
                               supported.framerate == mode.framerate &&
                               supported.format == mode.format;
                    });
                if (it == next.device.supportedModes.end())
                    throw std::invalid_argument("Unsupported camera mode");
                mode = *it;
            }
            value.currentMode = mode;
        }
        value.autoExposure = readBoolean(settings, "autoExposure", value.autoExposure);
        const auto& ranges = next.device.controlRanges;
        value.exposure = readInteger(settings, "exposure", value.exposure,
                                     ranges.exposure ? ranges.exposure->minimum : -32768,
                                     ranges.exposure ? ranges.exposure->maximum : 32767);
        value.brightness = readInteger(settings, "brightness", value.brightness,
                                       ranges.brightness ? ranges.brightness->minimum : -32768,
                                       ranges.brightness ? ranges.brightness->maximum : 32767);
        value.gain =
            readInteger(settings, "gain", value.gain, ranges.gain ? ranges.gain->minimum : -32768,
                        ranges.gain ? ranges.gain->maximum : 32767);
        value.contrast = readNumber(settings, "contrast", value.contrast, 0.0, 7.0);
        value.backlightCompensation = static_cast<BacklightCompensation>(readInteger(
            settings, "backlightCompensation", static_cast<int>(value.backlightCompensation),
            ranges.backlightCompensation ? ranges.backlightCompensation->minimum : 0,
            ranges.backlightCompensation ? ranges.backlightCompensation->maximum : 2));
        value.streamOrientation = static_cast<StreamOrientation>(readInteger(
            settings, "streamOrientation", static_cast<int>(value.streamOrientation), 0, 3));
        value.streamResolutionDivisor = readInteger(settings, "streamResolutionDivisor",
                                                    value.streamResolutionDivisor, 1, 65536);
        value.streamFramerate =
            readInteger(settings, "streamFramerate", value.streamFramerate, 0, 240);
    }

}  // namespace camera_preferences
