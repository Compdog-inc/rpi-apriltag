#include "pipeline/CameraPipeline.h"

#include <algorithm>

nlohmann::json CameraPipeline::makeSnapshot(
    bool connected, int width, int height, double fps, double latencyMs,
    uint64_t frames, const nlohmann::json &targets, nlohmann::json robotPose,
    nlohmann::json rawRobotPose) const
{
    const CameraSettings settings = cameraSettings;
    const ApriltagDetectorSettings detection = detectionSettings;
    std::vector<uint8_t> ids(tagIds.begin(), tagIds.end());
    std::sort(ids.begin(), ids.end());

    nlohmann::json modes = nlohmann::json::array();
    for (const CameraMode &mode : settings.device.supportedModes)
    {
        modes.push_back({
            {"width", mode.width},
            {"height", mode.height},
            {"framerate", mode.framerate},
            {"format", mode.format == CameraFormat::MJPEG ? "MJPEG" :
                           mode.format == CameraFormat::YUYV ? "YUYV" : "GRAY8"},
        });
    }

    return {
        {"camera",
         {
             {"id", id},
             {"name", settings.device.name},
             {"active", active},
             {"connected", connected},
             {"width", width},
             {"height", height},
             {"fps", fps},
             {"modes", std::move(modes)},
             {"settings",
              {
                  {"modeIndex", settings.modeIndex},
                  {"autoExposure", settings.autoExposure},
                  {"exposure", settings.exposure},
                  {"brightness", settings.brightness},
                  {"gain", settings.gain},
                  {"backlightCompensation", static_cast<uint8_t>(settings.backlightCompensation)},
                  {"calibration", cameraCalibrationToJson(calibration)},
                  {"stream", streamSettingsToJson(streamSettings)},
              }},
         }},
        {"vision",
         {
             {"family", "Circle21h7"},
             {"settings",
              {
                  {"tagIds", ids},
                  {"decimate", detection.decimate},
                  {"blur", detection.blur},
                  {"threads", detection.threads},
                  {"decisionMargin", detection.decisionMargin},
                  {"refineEdges", detection.refineEdges},
                  {"poseEstimation", calibration && detection.poseEstimation},
                  {"snapRobotPoseToFloor", detection.snapRobotPoseToFloor},
                  {"alwaysUseSingleTagPoseEstimation", detection.alwaysUseSingleTagPoseEstimation},
                  {"singleTagPoseAlgorithm", detection.singleTagPoseAlgorithm},
              }},
             {"targets", targets},
             {"robotPose", std::move(robotPose)},
             {"rawRobotPose", std::move(rawRobotPose)},
         }},
        {"metrics",
         {
             {"fps", fps},
             {"latencyMs", latencyMs},
             {"framesProcessed", frames},
         }},
    };
}

