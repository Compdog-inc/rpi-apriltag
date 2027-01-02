#include "control/DeviceState.h"

#include <algorithm>
#include <vector>

#include "device/platform.h"

using camera_preferences::makeCameraSettings;
using camera_preferences::robotToCameraToJson;

namespace {
    nlohmann::json makeCameraState(const std::string& id, const CameraData& saved,
                                   const PipelineMap& pipelines) {
        const auto pipeline = pipelines.find(id);
        if (pipeline != pipelines.end()) {
            return pipeline->second->snapshot();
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

    for (const std::string& id : ids) {
        const CameraData& saved = preferences.at(id);
        auto cameraState = makeCameraState(id, saved, pipelines);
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
        {"fieldLayout", fieldTags},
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
         }},
    };
}
