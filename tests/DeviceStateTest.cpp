#include "control/CameraPreferences.h"
#include "control/DeviceState.h"
#include "device/platform.h"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>

namespace Logger
{
    std::shared_ptr<spdlog::logger> get(const std::string &) { return spdlog::default_logger(); }
}

namespace platform
{
    std::string getName() { return "test"; }
    SystemTelemetry getSystemTelemetry()
    {
        SystemTelemetry telemetry;
        telemetry.cpuUsagePercent = 25.0;
        return telemetry;
    }
}

class TestPipeline : public Pipeline
{
public:
    const std::string &getId() const override { return id; }
    void start() override {}
    void stop() override {}
    nlohmann::json snapshot() const override
    {
        return {
            {"camera", {{"id", id}, {"connected", false}, {"width", 640}, {"height", 480}}},
            {"vision", {{"family", "Circle21h7"}, {"targets", nlohmann::json::array()}}},
            {"metrics", {{"fps", 20.0}, {"latencyMs", 5.0}, {"framesProcessed", 12}}},
        };
    }

private:
    std::string id = "b";
};

int main()
{
    const auto directory = std::filesystem::temp_directory_path() /
                           ("goatvision-state-test-" + std::to_string(
                               std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(std::filesystem::create_directory(directory));
    const auto settingsFile = directory / "cameras.json";
    CameraPreferences inactive;
    inactive.device = {.name = "Same camera", .path = "path-a", .id = "a",
                       .supportedModes = {{CameraFormat::MJPEG, CameraEncoding::BGR, 640, 480, 30}}};
    inactive.physicalId = "physical-a";
    inactive.displayName = "Front";
    inactive.configured = true;
    inactive.tagIds = {8, 2};
    inactive.detection.poseEstimation = true;
    inactive.calibration = CameraCalibration{500, 501, 320, 240, {0.1, 0, 0, 0, 0, 0, 0, 0}, 640, 480};
    inactive.device.controlRanges.exposure = CameraControlRange{-8, 2, 1};
    inactive.device.controlRanges.brightness = CameraControlRange{0, 255, 5};
    inactive.stream = {2, 2, 15};
    inactive.detection.singleTagPoseAlgorithm = "averagePose";
    inactive.robotToCamera = Transform3d(
        Translation3d(units::length::meter_t(1.25), units::length::meter_t(0), units::length::meter_t(0)),
        Rotation3d());

    CameraPreferences active = inactive;
    active.device.id = "b";
    active.physicalId = "physical-b";
    active.displayName = "Rear";
    active.active = true;
    CameraPreferencesMap original{{"a", inactive}, {"b", active}};
    assert(camera_preferences::save(settingsFile, original));
    CameraPreferencesMap loaded;
    camera_preferences::load(settingsFile, loaded);
    assert(loaded.size() == 2);
    assert(loaded.at("a").physicalId == "physical-a");
    assert(loaded.at("b").displayName == "Rear" && loaded.at("b").active);
    assert(loaded.at("a").tagIds == inactive.tagIds);
    assert(loaded.at("a").detection.singleTagPoseAlgorithm == "averagePose");
    assert(loaded.at("a").robotToCamera == inactive.robotToCamera);
    assert(loaded.at("a").calibration->fx == 500 && loaded.at("a").stream.fps == 15);
    assert(loaded.at("a").device.controlRanges.exposure->minimum == -8);
    assert(loaded.at("a").device.controlRanges.brightness->step == 5);
    assert(loaded.at("a").detection.poseEstimation);

    const auto layout = ApriltagFieldLayout::create2027OverrideFieldLayout();
    const auto now = std::chrono::steady_clock::now();
    const auto empty = makeDeviceState({}, {}, {}, layout, nlohmann::json::array(), now);
    assert(empty["camera"]["name"] == "No camera discovered");
    assert(empty["vision"]["robotPose"].is_null());
    assert(empty["vision"]["rawRobotPose"].is_null());
    assert(empty["cameras"].empty() && empty["metrics"]["activeCameras"] == 0);

    PipelineMap pipelines{{"b", std::make_shared<TestPipeline>()}};
    const auto state = makeDeviceState(loaded, pipelines, {"a"}, layout,
                                       nlohmann::json::array(), now);
    assert(state["camera"]["id"] == "b");
    assert(state["cameras"].size() == 2);
    assert(state["cameras"][0]["camera"]["discovered"] == true);
    assert(state["cameras"][0]["camera"]["connected"] == true);
    assert(state["cameras"][1]["camera"]["connected"] == false);
    assert(state["cameras"][1]["camera"]["physicalId"] == "physical-b");
    assert(state["cameras"][1]["camera"]["displayName"] == "Rear");
    assert(state["cameras"][1]["camera"]["settings"]["calibration"]["fx"] == 500);
    assert(state["cameras"][1]["camera"]["settings"]["stream"]["orientation"] == 2);
    assert(state["cameras"][1]["camera"]["settings"]["controlRanges"]["exposure"]["minimum"] == -8);
    assert(state["cameras"][1]["camera"]["settings"]["streamFrameRates"] == nlohmann::json::array({15, 30}));
    assert(state["vision"]["settings"]["tagIds"] == nlohmann::json::array({2, 8}));
    assert(state["metrics"]["fps"] == 20.0 && state["metrics"]["latencyMs"] == 5.0);
    assert(state["metrics"]["activeCameras"] == 1 && state["metrics"]["connectedCameras"] == 0);
    assert(state["systemMetrics"]["cpuUsagePercent"] == 25.0);
    assert(state["systemMetrics"]["memoryUsagePercent"].is_null());

    {
        std::ofstream corrupt(settingsFile, std::ios::trunc);
        corrupt << "{";
    }
    camera_preferences::load(settingsFile, loaded);
    assert(loaded.empty());
    assert(std::filesystem::remove(settingsFile));
    assert(std::filesystem::remove(directory));
}
