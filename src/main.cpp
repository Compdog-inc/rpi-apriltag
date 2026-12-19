#include <algorithm>
#include <atomic>
#include <chrono>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <numbers>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include "control/CameraIdentityPersistence.h"
#include "control/CameraMatching.h"
#include "control/DeviceWebSocket.h"
#include "control/RealtimeTelemetryPublisher.h"
#include "control/SettingsValidation.h"
#include "control/ShutdownSignal.h"
#include "device/platform.h"
#include "device/utils.h"
#include "logger.h"
#include "apriltag/ApriltagFieldLayout.h"
#include "mjpeg/MJPEGWriter.h"
#include "pipeline/CameraPipeline.h"
#include "radio/RadioManager.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif

using namespace std::chrono_literals;

namespace
{
    struct CameraPreferences
    {
        CameraDevice device;
        // The public device ID remains stable for pipelines and stream URLs.
        std::string physicalId;
        std::string displayName;
        bool configured = false;
        bool active = false;
        Transform3d robotToCamera;
        uint8_t modeIndex = 0;
        bool autoExposure = true;
        int16_t exposure = -9;
        int16_t brightness = 0;
        int16_t gain = 0;
        BacklightCompensation backlightCompensation = BacklightCompensation::OFF;
        ApriltagDetectorSettings detection;
        std::unordered_set<uint8_t> tagIds;
    };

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
                {"format", mode.format == CameraFormat::MJPEG ? "MJPEG" :
                               mode.format == CameraFormat::YUYV ? "YUYV" : "GRAY8"},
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
        };
        for (const nlohmann::json &mode : value.at("modes"))
            device.supportedModes.push_back(modeFromJson(mode));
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
                                      const Transform3d &current = Transform3d())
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

    void loadPreferences(const std::filesystem::path &path,
                         std::unordered_map<std::string, CameraPreferences> &preferences,
                         const std::shared_ptr<spdlog::logger> &logger)
    {
        if (!std::filesystem::exists(path))
            return;

        try
        {
            std::ifstream input(path);
            const nlohmann::json document = nlohmann::json::parse(input);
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
                saved.exposure = camera.value("exposure", int16_t{-9});
                saved.brightness = camera.value("brightness", int16_t{0});
                saved.gain = camera.value("gain", int16_t{0});
                saved.backlightCompensation = static_cast<BacklightCompensation>(
                    camera.value("backlightCompensation", uint8_t{0}));
                if (camera.contains("robotToCamera"))
                    saved.robotToCamera = robotToCameraFromJson(camera.at("robotToCamera"));

                const nlohmann::json detection = item.value("detection", nlohmann::json::object());
                saved.detection.decimate = detection.value("decimate", 1.0);
                saved.detection.blur = detection.value("blur", 0.0);
                saved.detection.threads = detection.value("threads", uint8_t{4});
                saved.detection.decisionMargin = detection.value("decisionMargin", 30.0);
                saved.detection.refineEdges = detection.value("refineEdges", true);
                saved.detection.poseEstimation = detection.value("poseEstimation", false);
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
        catch (const std::exception &error)
        {
            logger->error("Unable to load camera settings from '{}': {}", path.string(), error.what());
            preferences.clear();
        }
    }

    bool savePreferences(const std::filesystem::path &path,
                         const std::unordered_map<std::string, CameraPreferences> &preferences,
                         const std::shared_ptr<spdlog::logger> &logger)
    {
        try
        {
            std::vector<std::string> ids;
            ids.reserve(preferences.size());
            for (const auto &[id, saved] : preferences)
                if (saved.configured)
                    ids.push_back(id);
            if (ids.empty())
                return true;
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
                                ? 255 : static_cast<int>(next.device.supportedModes.size() - 1);
        next.modeIndex = static_cast<uint8_t>(readInteger(settings, "modeIndex", next.modeIndex, 0, std::min(maxMode, 255)));
        next.autoExposure = readBoolean(settings, "autoExposure", next.autoExposure);
        next.exposure = static_cast<int16_t>(readInteger(settings, "exposure", next.exposure, -13, 0));
        next.brightness = static_cast<int16_t>(readInteger(settings, "brightness", next.brightness, -100, 100));
        next.gain = static_cast<int16_t>(readInteger(settings, "gain", next.gain, 0, 100));
        next.backlightCompensation = static_cast<BacklightCompensation>(
            readInteger(settings, "backlightCompensation", static_cast<int>(next.backlightCompensation), 0, 2));
        if (settings.contains("robotToCamera"))
            next.robotToCamera = robotToCameraFromJson(settings.at("robotToCamera"), next.robotToCamera);
    }

    void requireFields(const nlohmann::json &object, std::initializer_list<const char *> fields)
    {
        if (!object.is_object())
            throw std::invalid_argument("Import record must be an object");
        for (const char *field : fields)
            if (!object.contains(field))
                throw std::invalid_argument(std::string("Import is missing ") + field);
    }
}

int run()
{
    Logger::init();
    RadioManager radioManager;
    auto logger = Logger::get("Main");

    const std::filesystem::path webRoot = executable_directory().parent_path() / "web";
    if (!std::filesystem::exists(webRoot))
    {
        logger->error("Web root directory does not exist: {}", webRoot.string());
        return -1;
    }

    constexpr int websocketPort = 5800;
    constexpr int streamPort = 5801;
    const std::filesystem::path configFile = settingsPath();

    std::unordered_map<std::string, CameraPreferences> preferences;
    loadPreferences(configFile, preferences, logger);

    std::unordered_set<std::string> connectedDevices;
    const std::chrono::steady_clock::time_point processStarted = std::chrono::steady_clock::now();
    MJPEGWriter stream(streamPort);
    stream.start();
    if (!stream.isOpened())
        logger->error("Unable to start the camera stream listener on port {}", streamPort);

    DeviceWebSocket webSocket(webRoot, websocketPort);
    RealtimeTelemetryPublisher realtimeTelemetry(webSocket);
    std::unordered_map<std::string, std::shared_ptr<Pipeline>> pipelines;
    const auto ensurePipeline = [&](const std::string &id)
    {
        CameraPreferences &saved = preferences.at(id);
        if (!saved.active || pipelines.find(id) != pipelines.end())
            return;
        CameraSettings settings = makeCameraSettings(saved);
        if (!connectedDevices.contains(id))
            settings.device.supportedModes.clear();
        auto pipeline = std::make_shared<CameraPipeline>(
            settings.device, settings, stream);
        pipeline->setDetectionSettings(saved.detection, saved.tagIds);
        pipeline->setRobotToCamera(saved.robotToCamera);
        pipeline->start();
        pipelines.emplace(id, pipeline);
        realtimeTelemetry.add(pipeline);
    };

    for (const auto &[id, saved] : preferences)
    {
        (void)saved;
        ensurePipeline(id);
    }

    const ApriltagFieldLayout fieldLayout = ApriltagFieldLayout::create2027OverrideFieldLayout();
    nlohmann::json fieldTags = nlohmann::json::array();
    for (const ApriltagFieldPosition &tag : fieldLayout.getAllTags())
    {
        fieldTags.push_back({
            {"id", tag.id},
            {"discriminator", tag.discriminator},
            {"pose", poseToJson(tag.pose)},
        });
    }

    const auto createState = [&]()
    {
        std::vector<std::string> ids;
        ids.reserve(preferences.size());
        for (const auto &[id, _] : preferences)
            ids.push_back(id);
        std::sort(ids.begin(), ids.end());

        nlohmann::json cameras = nlohmann::json::array();
        nlohmann::json primaryCamera;
        nlohmann::json primaryVision;
        double totalFps = 0.0;
        double totalLatency = 0.0;
        uint64_t totalFrames = 0;
        size_t activeCount = 0;
        size_t connectedCount = 0;
        for (const std::string &id : ids)
        {
            const CameraPreferences &saved = preferences.at(id);
            nlohmann::json cameraState;
            nlohmann::json visionState;
            nlohmann::json metricsState;
            const auto pipeline = pipelines.find(id);
            if (pipeline != pipelines.end())
            {
                const nlohmann::json snapshot = pipeline->second->snapshot();
                cameraState = snapshot.at("camera");
                visionState = snapshot.at("vision");
                metricsState = snapshot.at("metrics");
            }
            else
            {
                const CameraSettings settings = makeCameraSettings(saved);
                nlohmann::json modes = nlohmann::json::array();
                for (const CameraMode &mode : saved.device.supportedModes)
                {
                    modes.push_back({
                        {"width", mode.width},
                        {"height", mode.height},
                        {"framerate", mode.framerate},
                        {"format", mode.format == CameraFormat::MJPEG ? "MJPEG" :
                                       mode.format == CameraFormat::YUYV ? "YUYV" : "GRAY8"},
                    });
                }
                cameraState = {
                    {"id", id},
                    {"name", saved.device.name},
                    {"active", false},
                    {"connected", false},
                    {"width", 0},
                    {"height", 0},
                    {"fps", 0.0},
                    {"modes", std::move(modes)},
                    {"settings",
                     {
                         {"modeIndex", settings.modeIndex},
                         {"autoExposure", settings.autoExposure},
                         {"exposure", settings.exposure},
                         {"brightness", settings.brightness},
                         {"gain", settings.gain},
                         {"backlightCompensation", static_cast<uint8_t>(settings.backlightCompensation)},
                         {"robotToCamera", robotToCameraToJson(saved.robotToCamera)},
                     }},
                };
                std::vector<uint8_t> tagIds(saved.tagIds.begin(), saved.tagIds.end());
                std::sort(tagIds.begin(), tagIds.end());
                visionState = {
                    {"family", "Circle21h7"},
                    {"settings",
                     {
                         {"tagIds", tagIds},
                         {"decimate", saved.detection.decimate},
                         {"blur", saved.detection.blur},
                         {"threads", saved.detection.threads},
                         {"decisionMargin", saved.detection.decisionMargin},
                         {"refineEdges", saved.detection.refineEdges},
                         {"poseEstimation", saved.detection.poseEstimation},
                         {"snapRobotPoseToFloor", saved.detection.snapRobotPoseToFloor},
                         {"alwaysUseSingleTagPoseEstimation", saved.detection.alwaysUseSingleTagPoseEstimation},
                         {"singleTagPoseAlgorithm", saved.detection.singleTagPoseAlgorithm},
                     }},
                    {"targets", nlohmann::json::array()},
                };
                metricsState = {{"fps", 0.0}, {"latencyMs", 0.0}, {"framesProcessed", 0}};
            }
            const CameraSettings current = makeCameraSettings(saved);
            cameraState["active"] = saved.active;
            cameraState["configured"] = saved.configured;
            cameraState["name"] = saved.device.name;
            cameraState["physicalId"] = saved.physicalId;
            if (!saved.displayName.empty())
                cameraState["displayName"] = saved.displayName;
            cameraState["settings"] = {
                {"modeIndex", current.modeIndex}, {"autoExposure", saved.autoExposure},
                {"exposure", saved.exposure}, {"brightness", saved.brightness},
                {"gain", saved.gain},
                {"backlightCompensation", static_cast<uint8_t>(saved.backlightCompensation)},
                {"robotToCamera", robotToCameraToJson(saved.robotToCamera)},
            };
            std::vector<uint8_t> currentTagIds(saved.tagIds.begin(), saved.tagIds.end());
            std::sort(currentTagIds.begin(), currentTagIds.end());
            visionState["settings"] = {
                {"tagIds", currentTagIds}, {"decimate", saved.detection.decimate},
                {"blur", saved.detection.blur}, {"threads", saved.detection.threads},
                {"decisionMargin", saved.detection.decisionMargin}, {"refineEdges", saved.detection.refineEdges},
                {"poseEstimation", saved.detection.poseEstimation},
                {"snapRobotPoseToFloor", saved.detection.snapRobotPoseToFloor},
                {"alwaysUseSingleTagPoseEstimation", saved.detection.alwaysUseSingleTagPoseEstimation},
                {"singleTagPoseAlgorithm", saved.detection.singleTagPoseAlgorithm},
            };
            cameraState["discovered"] = connectedDevices.contains(id);
            if (pipeline == pipelines.end())
                cameraState["connected"] = connectedDevices.contains(id);

            if (cameraState.value("active", false))
            {
                ++activeCount;
                if (cameraState.value("connected", false))
                    ++connectedCount;
            }
            totalFps += metricsState.value("fps", 0.0);
            totalLatency += metricsState.value("latencyMs", 0.0);
            totalFrames += metricsState.value("framesProcessed", uint64_t{0});
            cameras.push_back({{"camera", cameraState}, {"vision", visionState}, {"metrics", metricsState}});
            if (primaryCamera.is_null() || (!primaryCamera.value("active", false) &&
                                            cameraState.value("active", false)))
            {
                primaryCamera = cameraState;
                primaryVision = visionState;
            }
        }

        if (primaryCamera.is_null())
        {
            primaryCamera = {
                {"id", ""},
                {"name", "No camera discovered"},
                {"active", false},
                {"configured", false},
                {"discovered", false},
                {"connected", false},
                {"width", 0},
                {"height", 0},
                {"fps", 0.0},
                {"modes", nlohmann::json::array()},
                {"settings",
                 {
                     {"modeIndex", 0},
                     {"autoExposure", true},
                     {"exposure", -9},
                     {"brightness", 0},
                     {"gain", 0},
                     {"backlightCompensation", 0},
                     {"robotToCamera", robotToCameraToJson(Transform3d())},
                 }},
            };
            primaryVision = {
                {"family", "Circle21h7"},
                {"settings",
                 {
                     {"tagIds", nlohmann::json::array()},
                     {"decimate", 1.0},
                     {"blur", 0.0},
                     {"threads", 4},
                     {"decisionMargin", 30.0},
                     {"refineEdges", true},
                     {"poseEstimation", false},
                     {"snapRobotPoseToFloor", false},
                     {"alwaysUseSingleTagPoseEstimation", false},
                     {"singleTagPoseAlgorithm", "closestToFloor"},
                 }},
                {"targets", nlohmann::json::array()},
            };
        }

        const platform::SystemTelemetry systemTelemetry = platform::getSystemTelemetry();
        return nlohmann::json{
            {"device",
             {
                 {"name", "Goat Vision"},
                 {"platform", platform::getName()},
                 {"version", GOATVISION_VERSION},
                 {"imageVersion", systemTelemetry.imageVersion},
                 {"hardwareModel", systemTelemetry.hardwareModel},
                 {"gpuAcceleration", systemTelemetry.gpuAcceleration},
                 {"ipAddress", systemTelemetry.ipAddress},
                 {"diskUsagePercent", systemTelemetry.diskUsagePercent
                                          ? nlohmann::json(*systemTelemetry.diskUsagePercent)
                                          : nlohmann::json(nullptr)},
                 {"uptimeSeconds", std::chrono::duration_cast<std::chrono::seconds>(
                                       std::chrono::steady_clock::now() - processStarted)
                                       .count()},
             }},
            {"camera", std::move(primaryCamera)},
            {"cameras", std::move(cameras)},
            {"fieldTags", fieldTags},
            {"tagSizeMeters", fieldLayout.getTagSize().to<double>()},
            {"vision", std::move(primaryVision)},
            {"metrics",
             {
                 {"fps", totalFps},
                 {"latencyMs", activeCount == 0 ? 0.0 : totalLatency / activeCount},
                 {"framesProcessed", totalFrames},
                 {"activeCameras", activeCount},
                 {"connectedCameras", connectedCount},
             }},
            {"systemMetrics",
             {
                 {"cpuUsagePercent", systemTelemetry.cpuUsagePercent
                                        ? nlohmann::json(*systemTelemetry.cpuUsagePercent)
                                        : nlohmann::json(nullptr)},
                 {"memoryUsagePercent", systemTelemetry.memoryUsagePercent
                                           ? nlohmann::json(*systemTelemetry.memoryUsagePercent)
                                           : nlohmann::json(nullptr)},
                 {"cpuTemperatureCelsius", systemTelemetry.cpuTemperatureCelsius
                                               ? nlohmann::json(*systemTelemetry.cpuTemperatureCelsius)
                                               : nlohmann::json(nullptr)},
                 {"networkUsageMbps", systemTelemetry.networkUsageMbps
                                          ? nlohmann::json(*systemTelemetry.networkUsageMbps)
                                          : nlohmann::json(nullptr)},
             }},
        };
    };

    const auto persist = [&]()
    {
        if (!savePreferences(configFile, preferences, logger))
            throw std::runtime_error("Unable to persist camera settings");
    };

    webSocket.publish(createState());
    std::atomic_bool webServerRunning{true};
    std::jthread webServerThread([&webSocket, &webServerRunning](std::stop_token stopToken)
                                 {
                                     webSocket.run(stopToken);
                                     webServerRunning = false;
                                 });

    auto nextDiscovery = std::chrono::steady_clock::now();
    auto lastStatePublish = nextDiscovery;
    std::vector<CameraIdentity> lastDiscoveredIdentities;
    std::string maintenanceAction;
    while (maintenanceAction.empty() && !ShutdownSignal::stopRequested())
    {
        const auto now = std::chrono::steady_clock::now();
        if (now >= nextDiscovery)
        {
            nextDiscovery = now + 1s;
            try
            {
                const std::vector<CameraDevice> devices = platform::getAvailableCameras();
                bool changed = false;
                std::unordered_map<std::string, size_t> discoveredIdCounts;
                std::vector<CameraIdentity> allDiscoveredIdentities;
                for (const CameraDevice &device : devices)
                {
                    allDiscoveredIdentities.push_back({device.id, device.name});
                    if (!device.id.empty())
                        ++discoveredIdCounts[device.id];
                }
                lastDiscoveredIdentities = allDiscoveredIdentities;

                std::vector<CameraDevice> discovered;
                std::vector<CameraIdentity> discoveredIdentities;
                for (const CameraDevice &device : devices)
                {
                    if (device.id.empty() || discoveredIdCounts[device.id] != 1)
                    {
                        logger->warn("Ignoring a discovered camera with an empty or duplicate ID: {}", device.name);
                        continue;
                    }
                    discovered.push_back(device);
                    discoveredIdentities.push_back({device.id, device.name});
                }

                std::vector<std::string> savedIds;
                for (const auto &[id, saved] : preferences)
                {
                    (void)saved;
                    savedIds.push_back(id);
                }
                std::sort(savedIds.begin(), savedIds.end());
                std::vector<CameraIdentity> savedIdentities;
                for (const std::string &id : savedIds)
                {
                    const CameraPreferences &saved = preferences.at(id);
                    savedIdentities.push_back({saved.physicalId, saved.device.name});
                }
                const auto matches = matchCameras(savedIdentities, discoveredIdentities, allDiscoveredIdentities);

                std::vector<std::string> logicalIds;
                std::unordered_set<std::string> currentConnections;
                for (size_t i = 0; i < discovered.size(); ++i)
                {
                    std::string id;
                    if (matches[i])
                        id = savedIds[*matches[i]];
                    else
                    {
                        id = discovered[i].id;
                        size_t suffix = 2;
                        while (preferences.contains(id) || currentConnections.contains(id) ||
                               (id != discovered[i].id && discoveredIdCounts.contains(id)))
                            id = discovered[i].id + "-" + std::to_string(suffix++);
                    }
                    logicalIds.push_back(id);
                    currentConnections.insert(id);
                }

                bool topologyChanged = currentConnections != connectedDevices;
                for (size_t i = 0; i < discovered.size(); ++i)
                {
                    const auto saved = preferences.find(logicalIds[i]);
                    if (saved != preferences.end() &&
                        (saved->second.device.path != discovered[i].path ||
                         saved->second.physicalId != discovered[i].id))
                        topologyChanged = true;
                }
                if (topologyChanged)
                {
                    // Release all capture indices before any pipeline opens a reordered device.
                    realtimeTelemetry.clear();
                    for (auto &[id, pipeline] : pipelines)
                    {
                        pipeline->stop();
                        stream.setDisconnected(id, preferences.at(id).device.name);
                    }
                    pipelines.clear();
                }

                connectedDevices = currentConnections;
                for (size_t i = 0; i < discovered.size(); ++i)
                {
                    const CameraDevice &device = discovered[i];
                    const std::string &id = logicalIds[i];
                    auto [savedIt, inserted] = preferences.try_emplace(id);
                    CameraPreferences &saved = savedIt->second;
                    const std::string previousDevice = deviceToJson(saved.device).dump();
                    CameraDevice updatedDevice = device;
                    updatedDevice.id = id;
                    if (updatedDevice.supportedModes.empty() &&
                        !saved.device.supportedModes.empty())
                        updatedDevice.supportedModes = saved.device.supportedModes;
                    if (saved.physicalId != device.id)
                        changed = true;
                    saved.physicalId = device.id;
                    saved.device = updatedDevice;
                    if (!updatedDevice.supportedModes.empty() &&
                        saved.modeIndex >= updatedDevice.supportedModes.size())
                    {
                        saved.modeIndex = 0;
                        changed = true;
                    }
                    if (inserted)
                        changed = true;
                    else if (previousDevice != deviceToJson(updatedDevice).dump())
                        changed = true;
                    const auto pipeline = pipelines.find(id);
                    if (pipeline != pipelines.end())
                        dynamic_cast<CameraPipeline &>(*pipeline->second).updateDevice(updatedDevice);
                }
                for (const auto &[id, saved] : preferences)
                {
                    (void)saved;
                    ensurePipeline(id);
                }
                if (changed)
                    persist();
            }
            catch (const std::exception &error)
            {
                logger->error("Camera discovery failed: {}", error.what());
            }
        }

        for (const nlohmann::json &command : webSocket.takeCommands())
        {
            const std::string requestId = command.value("requestId", std::string{});
            try
            {
                const std::string type = command.at("type").get<std::string>();
                if (type == "restartSoftware" || type == "rebootDevice")
                {
                    if (!webServerRunning)
                        throw std::runtime_error("WebSocket server is not running; maintenance cancelled");
#ifdef _WIN32
                    if (type == "rebootDevice")
                        throw std::invalid_argument("Device reboot is not supported on Windows");
#else
                    if (type == "rebootDevice" && access("/sbin/reboot", X_OK) != 0)
                        throw std::invalid_argument("Device reboot is unavailable");
#endif
                    webSocket.respond({{"type", "ack"}, {"requestId", requestId}, {"ok", true}});
                    maintenanceAction = type;
                    break;
                }
                if (type == "importSettings")
                {
                    const auto &document = command.at("settings");
                    requireFields(document, {"version", "cameras"});
                    if (!document.at("version").is_number_integer() ||
                        document.at("version") != 1 || !document.at("cameras").is_array())
                        throw std::invalid_argument("Import requires version 1 and a camera array");

                    std::vector<ImportIdentity> imports, inventory;
                    std::vector<std::string> ids;
                    for (const auto &[id, saved] : preferences)
                    {
                        (void)saved;
                        ids.push_back(id);
                    }
                    std::sort(ids.begin(), ids.end());
                    for (const auto &id : ids)
                    {
                        const auto &saved = preferences.at(id);
                        inventory.push_back({id, saved.device.name, saved.physicalId});
                    }
                    for (const auto &item : document.at("cameras"))
                    {
                        requireFields(item, {"device", "active", "settings", "detection"});
                        const auto &device = item.at("device");
                        requireFields(device, {"id", "name"});
                        if (!device.at("id").is_string() || !device.at("name").is_string() ||
                            !item.at("active").is_boolean() ||
                            (item.contains("physicalId") && !item.at("physicalId").is_string()))
                            throw std::invalid_argument("Invalid import camera identity or active status");
                        if (item.contains("displayName") && !item.at("displayName").is_null())
                            cameraDisplayNameFromJson(item.at("displayName"));
                        requireFields(item.at("settings"), {"modeIndex", "autoExposure", "exposure",
                                                           "brightness", "gain", "backlightCompensation"});
                        requireFields(item.at("detection"), {"tagIds", "decimate", "blur", "threads",
                                                            "decisionMargin", "refineEdges"});
                        imports.push_back({device.at("id").get<std::string>(),
                                           device.at("name").get<std::string>(),
                                           item.value("physicalId", std::string{})});
                    }
                    const auto matches = resolveImportMatches(imports, inventory, lastDiscoveredIdentities);
                    std::vector<CameraPreferences> proposed;
                    for (size_t i = 0; i < imports.size(); ++i)
                    {
                        CameraPreferences next = preferences.at(ids[matches[i]]);
                        const auto &item = document.at("cameras").at(i);
                        next.configured = true;
                        next.active = item.at("active").get<bool>();
                        if (item.contains("displayName"))
                            next.displayName = item.at("displayName").is_null()
                                                   ? std::string{}
                                                   : cameraDisplayNameFromJson(item.at("displayName"));
                        readCameraSettings(item.at("settings"), next);
                        next.detection.poseEstimation = false;
                        next.detection.snapRobotPoseToFloor = false;
                        next.detection.alwaysUseSingleTagPoseEstimation = false;
                        next.detection.singleTagPoseAlgorithm = "closestToFloor";
                        readDetectionSettings(item.at("detection"), next.detection, next.tagIds);
                        proposed.push_back(std::move(next));
                    }
                    for (size_t i = 0; i < proposed.size(); ++i)
                    {
                        const std::string &id = ids[matches[i]];
                        CameraPreferences &saved = preferences.at(id);
                        const auto &next = proposed[i];
                        const bool cameraChanged =
                            saved.modeIndex != next.modeIndex || saved.autoExposure != next.autoExposure ||
                            saved.exposure != next.exposure || saved.brightness != next.brightness ||
                            saved.gain != next.gain || saved.backlightCompensation != next.backlightCompensation;
                        const bool robotToCameraChanged = saved.robotToCamera != next.robotToCamera;
                        const bool detectionChanged =
                            saved.tagIds != next.tagIds || saved.detection.decimate != next.detection.decimate ||
                            saved.detection.blur != next.detection.blur || saved.detection.threads != next.detection.threads ||
                            saved.detection.decisionMargin != next.detection.decisionMargin ||
                            saved.detection.refineEdges != next.detection.refineEdges ||
                            saved.detection.poseEstimation != next.detection.poseEstimation ||
                            saved.detection.snapRobotPoseToFloor != next.detection.snapRobotPoseToFloor ||
                            saved.detection.alwaysUseSingleTagPoseEstimation != next.detection.alwaysUseSingleTagPoseEstimation ||
                            saved.detection.singleTagPoseAlgorithm != next.detection.singleTagPoseAlgorithm;
                        saved = next;
                        auto pipeline = pipelines.find(id);
                        if (!saved.active && pipeline != pipelines.end())
                        {
                            realtimeTelemetry.remove(id);
                            pipeline->second->stop();
                            pipelines.erase(pipeline);
                            stream.unregisterCamera(id);
                        }
                        else if (saved.active && pipeline == pipelines.end())
                            ensurePipeline(id);
                        else if (saved.active)
                        {
                            auto &camera = dynamic_cast<CameraPipeline &>(*pipeline->second);
                            if (cameraChanged)
                                camera.setCameraSettings(makeCameraSettings(saved));
                            if (robotToCameraChanged)
                                camera.setRobotToCamera(saved.robotToCamera);
                            if (detectionChanged)
                                camera.setDetectionSettings(saved.detection, saved.tagIds);
                        }
                    }
                    persist();
                    webSocket.respond({{"type", "ack"}, {"requestId", requestId}, {"ok", true}});
                    continue;
                }
                const std::string cameraId = command.at("cameraId").get<std::string>();
                const auto savedIt = preferences.find(cameraId);
                if (savedIt == preferences.end())
                    throw std::invalid_argument("The requested camera is not in the discovered inventory");
                CameraPreferences &saved = savedIt->second;
                const auto pipeline = pipelines.find(cameraId);

                if (type == "activateCamera")
                {
                    saved.active = true;
                    saved.configured = true;
                    ensurePipeline(cameraId);
                    persist();
                }
                else if (type == "deactivateCamera")
                {
                    saved.active = false;
                    if (pipeline != pipelines.end())
                    {
                        realtimeTelemetry.remove(cameraId);
                        pipeline->second->stop();
                        pipelines.erase(pipeline);
                    }
                    stream.unregisterCamera(cameraId);
                    persist();
                }
                else if (type == "renameCamera")
                {
                    const std::string nextName = cameraDisplayNameFromJson(command.at("name"));
                    const std::string previousName = saved.displayName;
                    const bool previouslyConfigured = saved.configured;
                    saved.displayName = nextName;
                    saved.configured = true;
                    if (!savePreferences(configFile, preferences, logger))
                    {
                        saved.displayName = previousName;
                        saved.configured = previouslyConfigured;
                        throw std::runtime_error("Unable to persist camera settings");
                    }
                    webSocket.publish(createState());
                }
                else if (type == "setCameraSettings")
                {
                    if (pipeline == pipelines.end())
                        throw std::invalid_argument("Activate this camera before changing its settings");
                    CameraPipeline &cameraPipeline = dynamic_cast<CameraPipeline &>(*pipeline->second);
                    CameraSettings next = cameraPipeline.getCameraSettings();
                    const nlohmann::json &settings = command.at("settings");
                    Transform3d nextRobotToCamera = saved.robotToCamera;
                    if (settings.contains("robotToCamera"))
                        nextRobotToCamera = robotToCameraFromJson(
                            settings.at("robotToCamera"), saved.robotToCamera);
                    next.modeIndex = static_cast<uint8_t>(readInteger(
                        settings, "modeIndex", next.modeIndex, 0,
                        static_cast<int>(next.device.supportedModes.size()) - 1));
                    next.autoExposure = readBoolean(settings, "autoExposure", next.autoExposure);
                    next.exposure = static_cast<int16_t>(readInteger(settings, "exposure", next.exposure, -13, 0));
                    next.brightness = static_cast<int16_t>(readInteger(settings, "brightness", next.brightness, -100, 100));
                    next.gain = static_cast<int16_t>(readInteger(settings, "gain", next.gain, 0, 100));
                    next.backlightCompensation = static_cast<BacklightCompensation>(readInteger(
                        settings, "backlightCompensation",
                        static_cast<uint8_t>(next.backlightCompensation), 0, 2));
                    next.getMode();
                    cameraPipeline.setCameraSettings(next);
                    cameraPipeline.setRobotToCamera(nextRobotToCamera);
                    saved.modeIndex = next.modeIndex;
                    saved.autoExposure = next.autoExposure;
                    saved.exposure = next.exposure;
                    saved.brightness = next.brightness;
                    saved.gain = next.gain;
                    saved.backlightCompensation = next.backlightCompensation;
                    saved.robotToCamera = nextRobotToCamera;
                    persist();
                }
                else if (type == "setDetectionSettings")
                {
                    if (pipeline == pipelines.end())
                        throw std::invalid_argument("Activate this camera before changing its settings");
                    CameraPipeline &cameraPipeline = dynamic_cast<CameraPipeline &>(*pipeline->second);
                    ApriltagDetectorSettings next = cameraPipeline.getDetectionSettings();
                    const nlohmann::json &settings = command.at("settings");
                    auto nextTagIds = saved.tagIds;
                    readDetectionSettings(settings, next, nextTagIds);
                    saved.tagIds = nextTagIds;
                    saved.detection = next;
                    cameraPipeline.setDetectionSettings(next, std::move(nextTagIds));
                    persist();
                }
                else
                {
                    throw std::invalid_argument("Unknown request type");
                }

                webSocket.respond({
                    {"type", "ack"},
                    {"requestId", requestId},
                    {"ok", true},
                });
            }
            catch (const std::exception &error)
            {
                webSocket.respond({
                    {"type", "error"},
                    {"requestId", requestId},
                    {"message", error.what()},
                });
            }
        }

        if (now - lastStatePublish >= 1s)
        {
            webSocket.publish(createState());
            lastStatePublish = now;
        }

        std::this_thread::sleep_for(5ms);
    }

    realtimeTelemetry.stop();
    webServerThread.request_stop();
    webServerThread.join();
    for (auto &[id, pipeline] : pipelines)
    {
        pipeline->stop();
        stream.unregisterCamera(id);
    }
    stream.stop();
    return ShutdownSignal::stopRequested() || maintenanceAction.empty()
               ? 0 : (maintenanceAction == "restartSoftware" ? 1 : 2);
}

int main(int argc, char *argv[])
{
    (void)argc;
#ifdef _WIN32
    (void)argv;
#endif
    if (!ShutdownSignal::install())
    {
        std::fputs("Unable to install shutdown signal handlers\n", stderr);
        return 1;
    }
    const int action = run();
    if (action < 0)
        return 1;
#ifdef _WIN32
    if (action == 1)
    {
        std::vector<wchar_t> executable(32768);
        const DWORD length = GetModuleFileNameW(nullptr, executable.data(), static_cast<DWORD>(executable.size()));
        if (length == 0 || length >= executable.size())
        {
            Logger::get("Main")->error("Unable to determine executable path: {}", GetLastError());
            return 1;
        }
        std::wstring commandLine = GetCommandLineW();
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION process{};
        if (!CreateProcessW(executable.data(), commandLine.data(), nullptr, nullptr, FALSE, 0,
                            nullptr, nullptr, &startup, &process))
        {
            Logger::get("Main")->error("Unable to restart software: {}", GetLastError());
            return 1;
        }
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
#else
    if (action == 1)
        execv("/proc/self/exe", argv);
    else if (action == 2)
        execl("/sbin/reboot", "reboot", static_cast<char *>(nullptr));
    if (action != 0)
    {
        Logger::get("Main")->error("Unable to execute maintenance action: {}", std::strerror(errno));
        return 1;
    }
#endif
    return 0;
}
