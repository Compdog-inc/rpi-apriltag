#include <algorithm>

#include "pipeline/CameraPipeline.h"

nlohmann::json CameraPipeline::makeSnapshot(bool connected, int width, int height, double fps,
                                            double latencyMs, const nlohmann::json& targets,
                                            nlohmann::json rawRobotPose) const {
    if (!settings.device.active) {
        return {{"id", settings.device.id},
                {"name", settings.device.name},
                {"active", settings.device.active},
                {"physicalId", settings.physicalId},
                {"displayName", settings.displayName}};
    }

    std::vector<uint8_t> ids(settings.detectionSettings.tagFilterIds.begin(),
                             settings.detectionSettings.tagFilterIds.end());
    std::sort(ids.begin(), ids.end());

    nlohmann::json modes = nlohmann::json::array();
    for (const CameraMode& mode : settings.device.supportedModes) {
        modes.push_back({
            {"width", mode.width},
            {"height", mode.height},
            {"framerate", mode.framerate},
            {"format", mode.format == CameraFormat::MJPEG  ? "MJPEG"
                       : mode.format == CameraFormat::YUYV ? "YUYV"
                                                           : "GRAY8"},
        });
    }

    return {
        {"id", settings.device.id},
        {"name", settings.device.name},
        {"active", settings.device.active},
        {"physicalId", settings.physicalId},
        {"displayName", settings.displayName},
        {"connected", connected},
        {"currentWidth", width},
        {"currentHeight", height},
        {"currentFramerate", fps},
        {"currentLatency", latencyMs},
        {"robotToCamera", camera_preferences::robotToCameraToJson(settings.robotToCamera)},
        {"calibrations", cameraCalibrationsToJson(settings.calibrations)},
        {"controlRanges", cameraControlRangesToJson(settings.device.controlRanges)},
        {"cameraSettings",
         {
             {"supportedModes", modes},
             {"currentMode",
              settings.cameraSettings.currentMode.has_value() ? std::set<std::pair<std::string, nlohmann::json>>{
                  {"width", settings.cameraSettings.currentMode.value().width},
                  {"height", settings.cameraSettings.currentMode.value().height},
                  {"framerate", settings.cameraSettings.currentMode.value().framerate},
                  {"format",
                   settings.cameraSettings.currentMode.value().format == CameraFormat::MJPEG
                       ? "MJPEG"
                   : settings.cameraSettings.currentMode.value().format == CameraFormat::YUYV
                       ? "YUYV"
                       : "GRAY8"},
              } : std::set<std::pair<std::string, nlohmann::json>>{}},
             {"autoExposure", settings.cameraSettings.autoExposure},
             {"exposure", settings.cameraSettings.exposure},
             {"brightness", settings.cameraSettings.brightness},
             {"gain", settings.cameraSettings.gain},
             {"backlightCompensation", static_cast<uint8_t>(settings.cameraSettings.backlightCompensation)},
             {"streamOrientation", settings.cameraSettings.streamOrientation},
             {"streamResolutionDivisor", settings.cameraSettings.streamResolutionDivisor},
             {"streamFramerate", settings.cameraSettings.streamFramerate}
         }},
        {"detectionSettings",
         {
            {"tagFamily", settings.detectionSettings.tagFamily},
             {"tagFilterIds", ids},
             {"decimate", settings.detectionSettings.decimate},
             {"blur", settings.detectionSettings.blur},
             {"threads", settings.detectionSettings.threads},
             {"decisionMargin", settings.detectionSettings.decisionMargin},
             {"refineEdges", settings.detectionSettings.refineEdges},
             {"enablePoseEstimation", settings.detectionSettings.enablePoseEstimation},
             {"snapRobotPoseToFloor", settings.detectionSettings.snapRobotPoseToFloor},
             {"alwaysUseSingleTagPoseEstimation", settings.detectionSettings.alwaysUseSingleTagPoseEstimation},
             {"singleTagPoseAlgorithm", settings.detectionSettings.singleTagPoseAlgorithm},
         }},
        {"targets", targets},
        {"rawRobotPose", std::move(rawRobotPose)},
    };
}
