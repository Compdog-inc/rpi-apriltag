#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>

#include "control/CameraPreferences.h"
#include "control/DeviceState.h"
#include "device/platform.h"

namespace Logger {
    std::shared_ptr<spdlog::logger> get(const std::string&) {
        return spdlog::default_logger();
    }
}  // namespace Logger

namespace platform {
    std::string getName() {
        return "test";
    }
    SystemTelemetry getSystemTelemetry() {
        SystemTelemetry telemetry;
        telemetry.cpuUsagePercent = 25.0;
        return telemetry;
    }
}  // namespace platform

class TestPipeline : public Pipeline {
public:
    const std::string& getId() const override {
        return id;
    }
    void start() override {}
    void stop() override {}
    nlohmann::json snapshot() const override {
        return {
            {"id", id},
            {"active", true},
            {"connected", false},
            {"displayName", "Stale pipeline name"},
            {"currentWidth", 640},
            {"currentHeight", 480},
            {"targets", nlohmann::json::array()},
            {"metrics", {{"fps", 20.0}, {"latencyMs", 5.0}, {"framesProcessed", 12}}},
        };
    }

private:
    std::string id = "b";
};

int main() {
    const auto directory =
        std::filesystem::temp_directory_path() /
        ("goatvision-state-test-" +
         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(std::filesystem::create_directory(directory));
    const auto settingsFile = directory / "cameras.json";
    CameraData inactive;
    inactive.device = {
        .name = "Same camera",
        .path = "path-a",
        .id = "a",
        .supportedModes = {{CameraFormat::MJPEG, CameraEncoding::BGR, 640, 480, 30}}};
    inactive.physicalId = "physical-a";
    inactive.displayName = "Front";
    inactive.detectionSettings.tagFilterIds = {8, 2};
    inactive.detectionSettings.enablePoseEstimation = true;
    inactive.calibrations.insert(
        CameraCalibration{500, 501, 320, 240, {0.1, 0, 0, 0, 0, 0, 0, 0}, 640, 480});
    inactive.device.controlRanges.exposure = CameraControlRange{-8, 2, 1};
    inactive.device.controlRanges.brightness = CameraControlRange{0, 255, 5};
    inactive.cameraSettings.streamOrientation = StreamOrientation::FLIPPED_180;
    inactive.cameraSettings.streamResolutionDivisor = 2;
    inactive.cameraSettings.streamFramerate = 15;
    inactive.detectionSettings.singleTagPoseAlgorithm = SingleTagPoseAlgorithm::AVERAGE_POSE;
    inactive.robotToCamera =
        Transform3d(Translation3d(units::length::meter_t(1.25), units::length::meter_t(0),
                                  units::length::meter_t(0)),
                    Rotation3d());

    CameraData active = inactive;
    active.device.id = "b";
    active.physicalId = "physical-b";
    active.displayName = "Rear";
    active.device.active = true;
    CameraPreferencesMap original{{"a", inactive}, {"b", active}};
    assert(camera_preferences::save(settingsFile, original));
    CameraPreferencesMap loaded;
    camera_preferences::load(settingsFile, loaded);
    assert(loaded.size() == 1);
    assert(!loaded.contains("a"));
    assert(loaded.at("b").displayName == "Rear" && loaded.at("b").device.active);
    assert(loaded.at("b").detectionSettings.tagFilterIds ==
           inactive.detectionSettings.tagFilterIds);
    assert(loaded.at("b").detectionSettings.singleTagPoseAlgorithm ==
           SingleTagPoseAlgorithm::AVERAGE_POSE);
    assert(loaded.at("b").robotToCamera == inactive.robotToCamera);
    assert(loaded.at("b").calibrations.begin()->fx == 500 &&
           loaded.at("b").cameraSettings.streamFramerate == 15);
    assert(loaded.at("b").device.controlRanges.exposure->minimum == -8);
    assert(loaded.at("b").device.controlRanges.brightness->step == 5);
    assert(loaded.at("b").detectionSettings.enablePoseEstimation);
    CameraData defaults;
    defaults.device = {.name = "Defaults", .path = "path-c", .id = "c"};
    defaults.device.active = true;
    assert(camera_preferences::save(settingsFile, {{"c", defaults}}));
    CameraPreferencesMap defaultLoaded;
    camera_preferences::load(settingsFile, defaultLoaded);
    assert(defaultLoaded.size() == 1 && defaultLoaded.at("c").device.active);
    assert(defaultLoaded.at("c").cameraSettings.autoExposure &&
           defaultLoaded.at("c").cameraSettings.exposure == -9);
    assert(defaultLoaded.at("c").calibrations.empty() &&
           !defaultLoaded.at("c").detectionSettings.enablePoseEstimation);
    assert(camera_preferences::save(settingsFile, original));

    const auto layout = ApriltagFieldLayout::create2027OverrideFieldLayout();
    const auto now = std::chrono::steady_clock::now();
    const auto empty = makeDeviceState({}, {}, {}, layout, nlohmann::json::array(), now);
    assert(empty["availableCameras"].empty());
    assert(empty["fieldLayout"]["tags"].empty());
    assert(empty["fieldLayout"]["name"] == "Override 2027");

    PipelineMap pipelines{{"b", std::make_shared<TestPipeline>()}};
    const auto state =
        makeDeviceState(loaded, pipelines, {"a"}, layout, nlohmann::json::array(), now);
    assert(state["availableCameras"].size() == 1);
    assert(!state["availableCameras"][0].contains("discovered"));
    assert(state["availableCameras"][0]["connected"] == false);
    assert(state["availableCameras"][0]["id"] == "b");
    assert(state["availableCameras"][0]["displayName"] == "Rear");
    assert(state["availableCameras"][0]["metrics"]["fps"] == 20.0);
    const auto discovered =
        makeDeviceState(original, pipelines, {"a"}, layout, nlohmann::json::array(), now);
    assert(discovered["availableCameras"].size() == 2);
    assert(!discovered["availableCameras"][0].contains("discovered"));
    assert(!discovered["availableCameras"][0].contains("supportedModes"));
    assert(discovered["availableCameras"][0].size() == 5);
    const auto unplugged =
        makeDeviceState(original, pipelines, {}, layout, nlohmann::json::array(), now);
    assert(unplugged["availableCameras"].size() == 1 &&
           unplugged["availableCameras"][0]["id"] == "b");
    assert(state["deviceMetrics"]["cpuUsagePercent"] == 25.0);
    assert(state["deviceMetrics"]["memoryUsagePercent"].is_null());

    {
        std::ofstream corrupt(settingsFile, std::ios::trunc);
        corrupt << "{";
    }
    camera_preferences::load(settingsFile, loaded);
    assert(loaded.empty());
    assert(std::filesystem::remove(settingsFile));
    assert(std::filesystem::remove(directory));
}
