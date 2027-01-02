#include <algorithm>
#include <unordered_map>

#include "control/DeviceController.h"
#include "control/RealtimeTelemetryPublisher.h"
#include "device/platform.h"
#include "mjpeg/MJPEGWriter.h"
#include "pipeline/CameraPipeline.h"

namespace {
    struct DiscoveryResult {
        std::vector<CameraDevice> devices;
        std::vector<std::string> logicalIds;
        std::unordered_set<std::string> connections;
        std::vector<CameraIdentity> allIdentities;
    };

    DiscoveryResult matchDiscoveredCameras(const std::vector<CameraDevice>& devices,
                                           const CameraPreferencesMap& preferences,
                                           const std::shared_ptr<spdlog::logger>& logger,
                                           std::vector<CameraIdentity>& lastDiscoveredIdentities) {
        DiscoveryResult result;
        std::unordered_map<std::string, size_t> discoveredIdCounts;
        for (const CameraDevice& device : devices) {
            result.allIdentities.push_back({device.id, device.name});
            if (!device.id.empty()) ++discoveredIdCounts[device.id];
        }
        lastDiscoveredIdentities = result.allIdentities;

        std::vector<CameraIdentity> discoveredIdentities;
        for (const CameraDevice& device : devices) {
            if (device.id.empty() || discoveredIdCounts[device.id] != 1) {
                logger->warn("Ignoring a discovered camera with an empty or duplicate ID: {}",
                             device.name);
                continue;
            }
            result.devices.push_back(device);
            discoveredIdentities.push_back({device.id, device.name});
        }

        std::vector<std::string> savedIds;
        for (const auto& [id, saved] : preferences) {
            (void)saved;
            savedIds.push_back(id);
        }
        std::sort(savedIds.begin(), savedIds.end());
        std::vector<CameraIdentity> savedIdentities;
        for (const std::string& id : savedIds) {
            const CameraData& saved = preferences.at(id);
            savedIdentities.push_back({saved.physicalId, saved.device.name});
        }
        const auto matches =
            matchCameras(savedIdentities, discoveredIdentities, result.allIdentities);

        for (size_t i = 0; i < result.devices.size(); ++i) {
            std::string id;
            if (matches[i])
                id = savedIds[*matches[i]];
            else {
                id = result.devices[i].id;
                size_t suffix = 2;
                while (preferences.contains(id) || result.connections.contains(id) ||
                       (id != result.devices[i].id && discoveredIdCounts.contains(id)))
                    id = result.devices[i].id + "-" + std::to_string(suffix++);
            }
            result.logicalIds.push_back(id);
            result.connections.insert(id);
        }
        return result;
    }

    bool topologyChanged(const DiscoveryResult& result, const CameraPreferencesMap& preferences,
                         const std::unordered_set<std::string>& connectedDevices) {
        if (result.connections != connectedDevices) return true;
        for (size_t i = 0; i < result.devices.size(); ++i) {
            const auto saved = preferences.find(result.logicalIds[i]);
            if (saved != preferences.end() &&
                (saved->second.device.path != result.devices[i].path ||
                 saved->second.physicalId != result.devices[i].id))
                return true;
        }
        return false;
    }
}  // namespace

void DeviceController::discoverCameras() {
    try {
        serialDevices = platform::getAvailableSerialDevices();
    } catch (const std::exception& error) {
        logger->error("Serial device discovery failed: {}", error.what());
    }
    try {
        const auto devices = platform::getAvailableCameras();
        DiscoveryResult result =
            matchDiscoveredCameras(devices, preferences, logger, lastDiscoveredIdentities);
        if (topologyChanged(result, preferences, connectedDevices)) {
            // Release all capture indices before any pipeline opens a reordered device.
            realtimeTelemetry.clear();
            for (auto& [id, pipeline] : pipelines) {
                pipeline->stop();
                stream.setDisconnected(id, preferences.at(id).device.name);
            }
            pipelines.clear();
        }

        connectedDevices = std::move(result.connections);
        for (auto it = preferences.begin(); it != preferences.end();) {
            if (!it->second.device.active && !connectedDevices.contains(it->first))
                it = preferences.erase(it);
            else
                ++it;
        }
        bool changed = false;
        for (size_t i = 0; i < result.devices.size(); ++i)
            changed = updateDiscoveredCamera(result.devices[i], result.logicalIds[i]) || changed;
        for (const auto& [id, saved] : preferences) {
            (void)saved;
            ensurePipeline(id);
        }
        if (changed) persist();
    } catch (const std::exception& error) {
        logger->error("Camera discovery failed: {}", error.what());
    }
}

bool DeviceController::updateDiscoveredCamera(const CameraDevice& device, const std::string& id) {
    auto [savedIt, inserted] = preferences.try_emplace(id);
    CameraData& saved = savedIt->second;
    const std::string previousDevice = camera_preferences::deviceToJson(saved.device).dump();
    CameraDevice updatedDevice = device;
    updatedDevice.id = id;
    updatedDevice.active = saved.device.active;
    updatedDevice.controlRanges = saved.device.controlRanges;
    updatedDevice.controlRanges.merge(device.controlRanges);
    bool changed = saved.physicalId != device.id;
    if (updatedDevice.controlRanges != saved.device.controlRanges) changed = true;
    if (updatedDevice.supportedModes.empty() && !saved.device.supportedModes.empty())
        updatedDevice.supportedModes = saved.device.supportedModes;
    saved.physicalId = device.id;
    saved.device = updatedDevice;
    const auto& ranges = saved.device.controlRanges;
    auto& settings = saved.cameraSettings;
    settings.device = updatedDevice;
    const int exposure = cameraControlValue(settings.exposure, ranges.exposure, -32768, 32767);
    const int brightness =
        cameraControlValue(settings.brightness, ranges.brightness, -32768, 32767);
    const int gain = cameraControlValue(settings.gain, ranges.gain, -32768, 32767);
    const int backlight = cameraControlValue(static_cast<int>(settings.backlightCompensation),
                                             ranges.backlightCompensation, 0, 2);
    const bool controlsChanged = settings.exposure != exposure ||
                                 settings.brightness != brightness || settings.gain != gain ||
                                 static_cast<int>(settings.backlightCompensation) != backlight;
    if (controlsChanged) {
        settings.exposure = exposure;
        settings.brightness = brightness;
        settings.gain = gain;
        settings.backlightCompensation = static_cast<BacklightCompensation>(backlight);
        changed = true;
    }
    if (!updatedDevice.supportedModes.empty() &&
        (!settings.currentMode ||
         std::find(updatedDevice.supportedModes.begin(), updatedDevice.supportedModes.end(),
                   *settings.currentMode) == updatedDevice.supportedModes.end()))
        settings.currentMode = updatedDevice.supportedModes.front();
    if (inserted || previousDevice != camera_preferences::deviceToJson(updatedDevice).dump())
        changed = true;
    const auto pipeline = pipelines.find(id);
    if (pipeline != pipelines.end()) {
        auto& camera = dynamic_cast<CameraPipeline&>(*pipeline->second);
        camera.updateDevice(updatedDevice);
        if (controlsChanged)
            camera.setCameraSettings(camera_preferences::makeCameraSettings(saved));
    }
    return changed && saved.device.active;
}
