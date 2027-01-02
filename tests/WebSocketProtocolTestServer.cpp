#include <atomic>
#include <chrono>
#include <cstdlib>
#include <thread>

#include "control/DeviceWebSocket.h"
#include "control/RealtimeTelemetryPublisher.h"
#include "logger.h"
#include "pipeline/Pipeline.h"

namespace Logger {
    std::shared_ptr<spdlog::logger> get(const std::string&) {
        return spdlog::default_logger();
    }
    std::filesystem::path logFilePath() {
        return {};
    }
}  // namespace Logger

class TestPipeline : public Pipeline {
public:
    const std::string& getId() const override {
        return id;
    }
    void start() override {}
    void stop() override {}
    nlohmann::json snapshot() const override {
        return {
            {"metrics", {{"fps", 30}, {"latencyMs", 2}, {"framesProcessed", ++frames}}},
            {"targets", nlohmann::json::array()},
            {"robotPose",
             {{"x", 1.0},
              {"y", 2.0},
              {"z", 0.0},
              {"roll", 0.0},
              {"pitch", 0.0},
              {"yaw", 0.5},
              {"sourceCameraId", "other"}}},
            {"rawRobotPose",
             {{"x", 1.1}, {"y", 2.1}, {"z", 0.1}, {"roll", 0.1}, {"pitch", 0.2}, {"yaw", 0.6}}}};
    }

private:
    std::string id = "cam";
    mutable std::atomic_uint64_t frames{0};
};

int main(int argc, char** argv) {
    if (argc != 3) return 1;
    DeviceWebSocket server(argv[2], std::atoi(argv[1]));
    const nlohmann::json camera = {
        {"id", "cam"},
        {"name", "Test camera"},
        {"active", true},
        {"connected", true},
        {"currentWidth", 640},
        {"currentHeight", 480},
        {"currentFramerate", 30},
        {"currentLatency", 2},
        {"robotToCamera", {{"x", 0}, {"y", 0}, {"z", 0}, {"roll", 0}, {"pitch", 0}, {"yaw", 0}}},
        {"calibrations", nlohmann::json::array()},
        {"controlRanges", nlohmann::json::object()},
        {"cameraSettings",
         {{"supportedModes",
           {{{"width", 640}, {"height", 480}, {"framerate", 30}, {"format", "MJPEG"}}}},
          {"autoExposure", true},
          {"exposure", -9},
          {"brightness", 0},
          {"gain", 0},
          {"contrast", 1.0},
          {"backlightCompensation", 0},
          {"streamOrientation", 0},
          {"streamResolutionDivisor", 1},
          {"streamFramerate", 30}}},
        {"detectionSettings",
         {{"tagFamily", "circle21h7"},
          {"tagFilterIds", nlohmann::json::array()},
          {"decimate", 1.0},
          {"blur", 0.0},
          {"threads", 4},
          {"decisionMargin", 30},
          {"refineEdges", true},
          {"enablePoseEstimation", false},
          {"snapRobotPoseToFloor", false},
          {"alwaysUseSingleTagPoseEstimation", false},
          {"singleTagPoseAlgorithm", 0}}},
        {"targets", nlohmann::json::array()},
        {"rawRobotPose",
         {{"x", 1.1}, {"y", 2.1}, {"z", 0.1}, {"roll", 0.1}, {"pitch", 0.2}, {"yaw", 0.6}}},
    };
    const nlohmann::json metrics = {{"fps", 30}, {"latencyMs", 2}, {"framesProcessed", 3}};
    nlohmann::json secondCamera = camera;
    secondCamera["id"] = "cam-2";
    secondCamera["physicalId"] = "physical-2";
    secondCamera["connected"] = false;
    nlohmann::json availableCamera = camera;
    availableCamera["id"] = "cam-3";
    availableCamera["physicalId"] = "physical-3";
    availableCamera["active"] = false;
    nlohmann::json state = {
        {"deviceInfo",
         {{"name", "test-device"}, {"platform", "test"}, {"version", "1"}, {"uptimeSeconds", 42}}},
        {"availableCameras", nlohmann::json::array({camera, secondCamera, availableCamera})},
        {"fieldLayout",
         {{"name", "Override 2027"}, {"tags", nlohmann::json::array()}, {"tagSizeMeters", 0.1651}}},
        {"availableFieldLayouts", nlohmann::json::array({"Override 2027"})},
        {"keepRadioEnabled", true},
        {"robotSerialPort", ""},
        {"availableRobotSerialPorts", nlohmann::json::array()},
        {"robotConnection", {{"connected", false}, {"poseRecent", false}, {"externalPoseMode", 0}}},
        {"deviceMetrics", nlohmann::json::object()},
    };
    server.broadcastState(state);
    std::jthread worker([&server](std::stop_token stop) { server.run(stop); });
    std::unique_ptr<RealtimeTelemetryPublisher> realtime;
    bool running = true;
    while (running) {
        server.pollLogs();
        for (const auto& command : server.takeClientMessages()) {
            command.respond(true);
            if (command.type == ClientMessageType::SET_CAMERA_DISPLAY_NAME) {
                for (auto& entry : state["availableCameras"])
                    if (entry["id"] == command.payload.at("cameraId"))
                        entry["displayName"] = command.payload.at("name");
                server.broadcastState(state);
            }
            if (command.type == ClientMessageType::UPDATE_CAMERA_SETTINGS &&
                command.payload.at("settings").value("testCadence", false)) {
                realtime = std::make_unique<RealtimeTelemetryPublisher>(server);
                realtime->add(std::make_shared<TestPipeline>());
                std::this_thread::sleep_for(std::chrono::milliseconds(1200));
            }
            if (command.type == ClientMessageType::UPDATE_CAMERA_SETTINGS &&
                command.payload.at("settings").value("testBurst", false)) {
                server.stallEventLoopForTesting();
                for (int i = 0; i < 1000; ++i)
                    server.broadcastCameraTelemetry(
                        "cam",
                        {{"metrics", {{"fps", 30}, {"latencyMs", 2}, {"framesProcessed", i}}},
                         {"targets", nlohmann::json::array()},
                         {"robotPose", nullptr}});
            }
            if (command.type == ClientMessageType::UPDATE_DETECTION_SETTINGS) {
                if (command.payload.at("settings").contains("enablePoseEstimation")) {
                    for (auto& entry : state["availableCameras"])
                        if (entry["id"] == command.payload.at("cameraId") &&
                            entry["active"] == true)
                            entry["detectionSettings"]["enablePoseEstimation"] =
                                command.payload.at("settings").at("enablePoseEstimation");
                }
                server.broadcastState(state);
                server.broadcastCameraTelemetry(
                    command.payload.at("cameraId").get<std::string>(),
                    {{"metrics", {{"fps", 30}, {"latencyMs", 2}, {"framesProcessed", 4242}}},
                     {"targets", nlohmann::json::array()}});
            }
            if (command.type == ClientMessageType::RESTART_SOFTWARE) running = false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    if (realtime) realtime->stop();
    worker.request_stop();
}
