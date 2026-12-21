#include "control/DeviceController.h"

#include "control/CameraIdentityPersistence.h"
#include "control/RealtimeTelemetryPublisher.h"
#include "control/SettingsValidation.h"
#include "mjpeg/MJPEGWriter.h"
#include "pipeline/CameraPipeline.h"

#include <algorithm>
#include <initializer_list>
#include <stdexcept>
#include <fstream>
#include "control/SettingsArchive.h"

namespace
{
    void requireFields(const nlohmann::json &object, std::initializer_list<const char *> fields)
    {
        if (!object.is_object())
            throw std::invalid_argument("Import record must be an object");
        for (const char *field : fields)
            if (!object.contains(field))
                throw std::invalid_argument(std::string("Import is missing ") + field);
    }

    ImportIdentity readImportIdentity(const nlohmann::json &item)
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
        return {device.at("id").get<std::string>(), device.at("name").get<std::string>(),
                item.value("physicalId", std::string{})};
    }
}

void DeviceController::importSettings(const nlohmann::json &document)
{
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
        imports.push_back(readImportIdentity(item));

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
        camera_preferences::readCameraSettings(item.at("settings"), next);
        next.detection.poseEstimation = false;
        next.detection.snapRobotPoseToFloor = false;
        next.detection.alwaysUseSingleTagPoseEstimation = false;
        next.detection.singleTagPoseAlgorithm = "closestToFloor";
        readDetectionSettings(item.at("detection"), next.detection, next.tagIds);
        if (!next.calibration)
            next.detection.poseEstimation = false;
        proposed.push_back(std::move(next));
    }
    for (size_t i = 0; i < proposed.size(); ++i)
        applyImportedPreferences(ids[matches[i]], proposed[i]);
    persist();
}

void DeviceController::applyImportedPreferences(const std::string &id, const CameraPreferences &next)
{
    CameraPreferences &saved = preferences.at(id);
    const bool cameraChanged =
        saved.modeIndex != next.modeIndex || saved.autoExposure != next.autoExposure ||
        saved.exposure != next.exposure || saved.brightness != next.brightness ||
        saved.gain != next.gain || saved.backlightCompensation != next.backlightCompensation;
    const bool robotToCameraChanged = saved.robotToCamera != next.robotToCamera;
    const bool calibrationChanged = cameraCalibrationToJson(saved.calibration) != cameraCalibrationToJson(next.calibration);
    const bool streamChanged = saved.stream != next.stream;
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
            camera.setCameraSettings(camera_preferences::makeCameraSettings(saved));
        if (robotToCameraChanged)
            camera.setRobotToCamera(saved.robotToCamera);
        if (calibrationChanged)
            camera.setCalibration(saved.calibration);
        if (streamChanged)
            camera.setStreamSettings(saved.stream);
        if (detectionChanged || calibrationChanged)
            camera.setDetectionSettings(saved.detection, saved.tagIds);
    }
}

std::vector<uint8_t> DeviceController::exportArchive() const
{
    nlohmann::json files = nlohmann::json::object();
    files["cameras.json"] = {{"version", 1}, {"cameras", nlohmann::json::array()}};
    files["robot.json"] = {{"port", ""}};
    for (const auto &name : {"cameras.json", "robot.json"})
    {
        const auto path = configFile.parent_path() / name;
        if (std::filesystem::exists(path))
        {
            std::ifstream file(path);
            files[name] = nlohmann::json::parse(file);
        }
    }
    files["global.json"] = globalSettings->json();
    return settings_archive::pack(files);
}

void DeviceController::importArchive(const std::vector<uint8_t> &archive)
{
    const auto files = settings_archive::unpack(archive);
    CameraPreferencesMap incoming;
    if (files.contains("cameras.json"))
    {
        camera_preferences::readDocument(files.at("cameras.json"), incoming);
        for (const auto &[id, value] : incoming)
        {
            if (preferences.contains(id))
            {
                auto next = value;
                const auto &current = preferences.at(id);
                if (current.device.id == value.device.id && !current.device.supportedModes.empty())
                {
                    next.device = current.device;
                    next.device.controlRanges.merge(value.device.controlRanges);
                }
                applyImportedPreferences(id, next);
            }
            else
            {
                preferences[id] = value;
                ensurePipeline(id);
            }
        }
        persist();
    }
    if (files.contains("robot.json"))
    {
        const auto &robot = files.at("robot.json");
        if (!robot.contains("port") || !robot.at("port").is_string())
            throw std::invalid_argument("robot.json must contain a port");
        robotLink.setPort(robot.at("port").get<std::string>(), poseTracker);
    }
    if (files.contains("global.json"))
        globalSettings->import(files.at("global.json"));
}
