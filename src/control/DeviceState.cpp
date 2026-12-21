#include "control/DeviceState.h"
#include "device/platform.h"

#include <algorithm>
#include <vector>

using camera_preferences::makeCameraSettings;
using camera_preferences::robotToCameraToJson;

namespace
{
    struct CameraStateSnapshot
    {
        nlohmann::json camera;
        nlohmann::json vision;
        nlohmann::json metrics;
    };

    CameraStateSnapshot makeCameraState(
        const std::string &id, const CameraPreferences &saved,
        const PipelineMap &pipelines,
        const std::unordered_set<std::string> &connectedDevices)
    {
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
                     {"poseEstimation", saved.calibration && saved.detection.poseEstimation},
                     {"snapRobotPoseToFloor", saved.detection.snapRobotPoseToFloor},
                     {"alwaysUseSingleTagPoseEstimation", saved.detection.alwaysUseSingleTagPoseEstimation},
                     {"singleTagPoseAlgorithm", saved.detection.singleTagPoseAlgorithm},
                 }},
                {"targets", nlohmann::json::array()},
                {"robotPose", nullptr},
                {"rawRobotPose", nullptr},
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
            {"calibration", cameraCalibrationToJson(saved.calibration)},
            {"stream", streamSettingsToJson(saved.stream)},
            {"controlRanges", cameraControlRangesToJson(saved.device.controlRanges)},
        };
        if (!saved.device.supportedModes.empty() && current.modeIndex < saved.device.supportedModes.size())
        {
            const auto mode = current.getMode();
            const auto sizes = streamResolutions(mode.width, mode.height);
            nlohmann::json options = nlohmann::json::array();
            for (const auto &size : sizes)
                options.push_back({{"width", size.width}, {"height", size.height}, {"divisor", size.divisor}});
            cameraState["settings"]["streamResolutions"] = options;
            cameraState["settings"]["streamFrameRates"] = streamFrameRates(mode.framerate);
        }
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

        return {std::move(cameraState), std::move(visionState), std::move(metricsState)};
    }

    void makeEmptyPrimaryState(nlohmann::json &primaryCamera, nlohmann::json &primaryVision)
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
                 {"calibration", nullptr},
                 {"stream", streamSettingsToJson(StreamSettings{})},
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
            {"robotPose", nullptr},
            {"rawRobotPose", nullptr},
        };
    }
}

nlohmann::json makeDeviceState(
    const CameraPreferencesMap &preferences,
    const PipelineMap &pipelines,
    const std::unordered_set<std::string> &connectedDevices,
    const ApriltagFieldLayout &fieldLayout,
    const nlohmann::json &fieldTags,
    std::chrono::steady_clock::time_point processStarted)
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
        auto [cameraState, visionState, metricsState] = makeCameraState(id, saved, pipelines, connectedDevices);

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
        makeEmptyPrimaryState(primaryCamera, primaryVision);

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
}
