#include "control/DeviceState.h"

#include <algorithm>
#include <vector>

#include "device/platform.h"
#include "pipeline/PipelineProfiling.h"

using camera_preferences::makeCameraSettings;
using camera_preferences::robotToCameraToJson;

namespace {
    nlohmann::json makeCameraState(const std::string& id, const CameraData& saved,
                                   const PipelineMap& pipelines) {
        const auto pipeline = pipelines.find(id);
        if (pipeline != pipelines.end() && saved.device.active) {
            auto state = pipeline->second->snapshot();
            if (state.is_object()) state["displayName"] = saved.displayName;
            return state;
        } else {
            return {
                {"id", id},
                {"name", saved.device.name},
                {"physicalId", saved.physicalId},
                {"displayName", saved.displayName},
                {"active", false},
            };
        }
    }
}  // namespace

nlohmann::json makeDeviceState(const CameraPreferencesMap& preferences,
                               const PipelineMap& pipelines,
                               const std::unordered_set<std::string>& connectedDevices,
                               const ApriltagFieldLayout& fieldLayout,
                               const nlohmann::json& fieldTags,
                               std::chrono::steady_clock::time_point processStarted) {
    std::vector<std::string> ids;
    ids.reserve(preferences.size());
    for (const auto& [id, _] : preferences)
        ids.push_back(id);
    std::sort(ids.begin(), ids.end());

    nlohmann::json cameras = nlohmann::json::array();
    nlohmann::json robotPose = nullptr;
    nlohmann::json lastCamera = nullptr;

    for (const std::string& id : ids) {
        const CameraData& saved = preferences.at(id);
        auto cameraState = makeCameraState(id, saved, pipelines);
        if (!saved.device.active && !connectedDevices.contains(id)) continue;
        if (cameraState.contains("active") && cameraState["active"] == true) {
            cameraState["connected"] =
                connectedDevices.contains(id) && cameraState.value("connected", false);
        }
        if (cameraState.contains("robotPose") && cameraState.at("robotPose").is_object()) {
            const auto& raw = cameraState.at("robotPose");
            nlohmann::json pose = nlohmann::json::object();
            for (const char* key : {"x", "y", "z", "roll", "pitch", "yaw"})
                if (raw.contains(key)) pose[key] = raw.at(key);
            robotPose = {{"pose", std::move(pose)},
                         {"usedTags", raw.value("usedTags", nlohmann::json::array())}};
            lastCamera = raw.value("sourceCameraId", id);
        }
        cameras.push_back(cameraState);
    }

    const platform::SystemTelemetry systemTelemetry = platform::getSystemTelemetry();
    return nlohmann::json{
        {"deviceInfo",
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
        {"availableCameras", std::move(cameras)},
        {"robotPose", std::move(robotPose)},
        {"lastContributingCameraId", std::move(lastCamera)},
        {"fieldLayout",
         {{"name", fieldLayout.getName()},
          {"tags", fieldTags},
          {"tagSizeMeters", fieldLayout.getTagSize().to<double>()}}},
        {"deviceMetrics",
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
             {"profiling", pipeline_profiling::Aggregate::empty()},
         }},
    };
}
