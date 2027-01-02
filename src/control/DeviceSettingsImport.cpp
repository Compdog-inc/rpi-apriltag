#include <algorithm>
#include <fstream>
#include <initializer_list>
#include <stdexcept>

#include "control/CameraIdentityPersistence.h"
#include "control/DeviceController.h"
#include "control/RealtimeTelemetryPublisher.h"
#include "control/SettingsArchive.h"
#include "control/SettingsValidation.h"
#include "mjpeg/MJPEGWriter.h"
#include "pipeline/CameraPipeline.h"

namespace {
    void requireFields(const nlohmann::json& object, std::initializer_list<const char*> fields) {
        if (!object.is_object()) throw std::invalid_argument("Import record must be an object");
        for (const char* field : fields)
            if (!object.contains(field))
                throw std::invalid_argument(std::string("Import is missing ") + field);
    }

    ImportIdentity readImportIdentity(const nlohmann::json& item) {
        requireFields(item, {"device", "active", "settings", "detection"});
        const auto& device = item.at("device");
        requireFields(device, {"id", "name"});
        if (!device.at("id").is_string() || !device.at("name").is_string() ||
            !item.at("active").is_boolean() ||
            (item.contains("physicalId") && !item.at("physicalId").is_string()))
            throw std::invalid_argument("Invalid import camera identity or active status");
        if (item.contains("displayName")) cameraDisplayNameFromJson(item.at("displayName"));
        requireFields(item.at("settings"),
                      {"autoExposure", "exposure", "brightness", "gain", "backlightCompensation"});
        requireFields(item.at("detection"), {"tagFilterIds", "decimate", "blur", "threads",
                                             "decisionMargin", "refineEdges"});
        return {device.at("id").get<std::string>(), device.at("name").get<std::string>(),
                item.value("physicalId", std::string{})};
    }
}  // namespace

void DeviceController::importSettings(const nlohmann::json& document) {
    requireFields(document, {"version", "cameras"});
    if (!document.at("version").is_number_integer() || document.at("version") != 1 ||
        !document.at("cameras").is_array())
        throw std::invalid_argument("Import requires version 1 and a camera array");

    std::vector<ImportIdentity> imports, inventory;
    std::vector<std::string> ids;
    for (const auto& [id, saved] : preferences) {
        (void)saved;
        ids.push_back(id);
    }
    std::sort(ids.begin(), ids.end());
    for (const auto& id : ids) {
        const auto& saved = preferences.at(id);
        inventory.push_back({id, saved.device.name, saved.physicalId});
    }
    for (const auto& item : document.at("cameras"))
        imports.push_back(readImportIdentity(item));

    const auto matches = resolveImportMatches(imports, inventory, lastDiscoveredIdentities);
    std::vector<CameraData> proposed;
    for (size_t i = 0; i < imports.size(); ++i) {
        CameraData next = preferences.at(ids[matches[i]]);
        const auto& item = document.at("cameras").at(i);
        next.device.active = item.at("active").get<bool>();
        if (item.contains("displayName"))
            next.displayName = cameraDisplayNameFromJson(item.at("displayName"));
        camera_preferences::readCameraSettings(item.at("settings"), next);
        next.detectionSettings = {};
        camera_preferences::readDetectionSettings(item.at("detection"), next.detectionSettings);
        if (next.calibrations.empty()) next.detectionSettings.enablePoseEstimation = false;
        proposed.push_back(std::move(next));
    }
    for (size_t i = 0; i < proposed.size(); ++i)
        applyImportedPreferences(ids[matches[i]], proposed[i]);
    persist();
}

void DeviceController::applyImportedPreferences(const std::string& id, const CameraData& next) {
    CameraData& saved = preferences.at(id);
    const bool cameraChanged = camera_preferences::cameraSettingsToJson(saved.cameraSettings) !=
                               camera_preferences::cameraSettingsToJson(next.cameraSettings);
    const bool robotToCameraChanged = saved.robotToCamera != next.robotToCamera;
    const bool calibrationChanged = saved.calibrations != next.calibrations;
    const bool detectionChanged =
        camera_preferences::detectionSettingsToJson(saved.detectionSettings) !=
        camera_preferences::detectionSettingsToJson(next.detectionSettings);
    saved = next;
    auto pipeline = pipelines.find(id);
    if (!saved.device.active && pipeline != pipelines.end()) {
        realtimeTelemetry.remove(id);
        pipeline->second->stop();
        pipelines.erase(pipeline);
        stream.unregisterCamera(id);
    }
    if (!saved.device.active)
        replayRecorder->deactivate(id);

    else if (saved.device.active && pipeline == pipelines.end())
        ensurePipeline(id);
    else if (saved.device.active) {
        auto& camera = dynamic_cast<CameraPipeline&>(*pipeline->second);
        if (cameraChanged) camera.setCameraSettings(camera_preferences::makeCameraSettings(saved));
        if (robotToCameraChanged) camera.setRobotToCamera(saved.robotToCamera);
        if (calibrationChanged) camera.setCalibrations(saved.calibrations);
        if (detectionChanged || calibrationChanged)
            camera.setDetectionSettings(saved.detectionSettings);
    }
}

std::vector<uint8_t> DeviceController::exportArchive() const {
    nlohmann::json files = nlohmann::json::object();
    files["cameras.json"] = {{"version", 1}, {"cameras", nlohmann::json::array()}};
    for (const auto& name : {"cameras.json"}) {
        const auto path = configFile.parent_path() / name;
        if (std::filesystem::exists(path)) {
            std::ifstream file(path);
            files[name] = nlohmann::json::parse(file);
        }
    }
    files["global.json"] = globalSettings->json();
    return settings_archive::pack(files);
}

void DeviceController::importArchive(const std::vector<uint8_t>& archive) {
    const auto files = settings_archive::unpack(archive);
    CameraPreferencesMap incoming;
    if (files.contains("cameras.json")) {
        camera_preferences::readDocument(files.at("cameras.json"), incoming);
        for (const auto& [id, value] : incoming) {
            if (!value.device.active) continue;
            if (preferences.contains(id)) {
                auto next = value;
                const auto& current = preferences.at(id);
                if (current.device.id == value.device.id &&
                    !current.device.supportedModes.empty()) {
                    next.device = current.device;
                    next.device.controlRanges.merge(value.device.controlRanges);
                    next.cameraSettings.device = next.device;
                }
                applyImportedPreferences(id, next);
            } else {
                preferences[id] = value;
                ensurePipeline(id);
            }
        }
        persist();
    }
    if (files.contains("global.json")) {
        globalSettings->import(files.at("global.json"));
        replayRecorder->setMemoryLimitMb(globalSettings->replayMemoryLimit());
        syncFieldLayout();
    }
}
