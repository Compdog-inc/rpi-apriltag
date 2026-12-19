#include "control/DeviceWebSocket.h"
#include "control/RealtimeTelemetryPublisher.h"
#include "logger.h"
#include "pipeline/Pipeline.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <thread>

namespace Logger
{
    std::shared_ptr<spdlog::logger> get(const std::string &) { return spdlog::default_logger(); }
    std::filesystem::path logFilePath() { return {}; }
}

class TestPipeline : public Pipeline
{
public:
    const std::string &getId() const override { return id; }
    void start() override {}
    void stop() override {}
    nlohmann::json snapshot() const override
    {
        return {{"metrics", {{"fps", 30}, {"latencyMs", 2}, {"framesProcessed", ++frames}}},
                {"vision",
                 {{"targets", nlohmann::json::array()},
                  {"robotPose", {{"x", 1.0}, {"y", 2.0}, {"z", 0.0},
                                 {"roll", 0.0}, {"pitch", 0.0}, {"yaw", 0.5},
                                 {"sourceCameraId", "other"}}},
                  {"rawRobotPose", {{"x", 1.1}, {"y", 2.1}, {"z", 0.1},
                                    {"roll", 0.1}, {"pitch", 0.2}, {"yaw", 0.6}}}}}};
    }

private:
    std::string id = "cam";
    mutable std::atomic_uint64_t frames{0};
};

int main(int argc, char **argv)
{
    if (argc != 3)
        return 1;
    DeviceWebSocket server(argv[2], std::atoi(argv[1]));
    const nlohmann::json camera = {
        {"id", "cam"}, {"name", "Test camera"}, {"active", true}, {"configured", true},
        {"discovered", true}, {"connected", true}, {"width", 640}, {"height", 480}, {"fps", 30},
        {"modes", {{{"width", 640}, {"height", 480}, {"framerate", 30}, {"format", "MJPEG"}}}},
        {"settings", {{"modeIndex", 0}, {"autoExposure", true}, {"exposure", -9},
                      {"brightness", 0}, {"gain", 0}, {"backlightCompensation", 0}}},
    };
    const nlohmann::json vision = {
        {"family", "Circle21h7"},
        {"settings", {{"tagIds", nlohmann::json::array()}, {"decimate", 1.0}, {"blur", 0.0},
                      {"threads", 4}, {"decisionMargin", 30}, {"refineEdges", true},
                      {"poseEstimation", false}}},
        {"targets", nlohmann::json::array()},
        {"robotPose", {{"x", 1.0}, {"y", 2.0}, {"z", 0.0},
                       {"roll", 0.0}, {"pitch", 0.0}, {"yaw", 0.5},
                       {"sourceCameraId", "other"}}},
        {"rawRobotPose", {{"x", 1.1}, {"y", 2.1}, {"z", 0.1},
                          {"roll", 0.1}, {"pitch", 0.2}, {"yaw", 0.6}}},
    };
    const nlohmann::json metrics = {{"fps", 30}, {"latencyMs", 2}, {"framesProcessed", 3}};
    nlohmann::json secondCamera = camera;
    secondCamera["id"] = "cam-2";
    secondCamera["physicalId"] = "physical-2";
    secondCamera["connected"] = false;
    secondCamera["discovered"] = false;
    nlohmann::json availableCamera = camera;
    availableCamera["id"] = "cam-3";
    availableCamera["physicalId"] = "physical-3";
    availableCamera["active"] = false;
    availableCamera["configured"] = false;
    nlohmann::json state = {
        {"device", {{"name", "test-device"}, {"platform", "test"},
                    {"version", "1"}, {"uptimeSeconds", 42}}},
        {"camera", camera}, {"vision", vision},
        {"cameras", {{{"camera", camera}, {"vision", vision}, {"metrics", metrics}},
                     {{"camera", secondCamera}, {"vision", vision}, {"metrics", metrics}},
                     {{"camera", availableCamera}, {"vision", vision}, {"metrics", metrics}}}},
        {"metrics", {{"fps", 30}, {"latencyMs", 2}, {"framesProcessed", 3},
                     {"activeCameras", 2}, {"connectedCameras", 1}}},
    };
    server.publish(state);
    std::jthread worker([&server](std::stop_token stop) { server.run(stop); });
    std::unique_ptr<RealtimeTelemetryPublisher> realtime;
    bool running = true;
    while (running)
    {
        server.pollLogs();
        for (const auto &command : server.takeCommands())
        {
            server.respond({{"type", "ack"}, {"requestId", command.at("requestId")},
                            {"ok", true}, {"echo", command}});
            if (command.at("type") == "renameCamera")
            {
                for (auto &entry : state["cameras"])
                    if (entry["camera"]["id"] == command.at("cameraId"))
                        entry["camera"]["displayName"] = command.at("name");
                if (state["camera"]["id"] == command.at("cameraId"))
                    state["camera"]["displayName"] = command.at("name");
                server.publish(state);
            }
            if (command.at("type") == "setCameraSettings" &&
                command.at("settings").value("testCadence", false))
            {
                realtime = std::make_unique<RealtimeTelemetryPublisher>(server);
                realtime->add(std::make_shared<TestPipeline>());
                std::this_thread::sleep_for(std::chrono::milliseconds(1200));
            }
            if (command.at("type") == "setCameraSettings" &&
                command.at("settings").value("testBurst", false))
            {
                server.stallEventLoopForTesting();
                for (int i = 0; i < 1000; ++i)
                    server.publishCameraTelemetry(
                        "cam", {{"metrics", {{"fps", 30}, {"latencyMs", 2}, {"framesProcessed", i}}},
                                {"vision", {{"targets", nlohmann::json::array()}, {"robotPose", nullptr}}}});
            }
            if (command.at("type") == "setDetectionSettings")
            {
                if (command.at("settings").contains("poseEstimation"))
                {
                    for (auto &entry : state["cameras"])
                        if (entry["camera"]["id"] == command.at("cameraId"))
                            entry["vision"]["settings"]["poseEstimation"] = command.at("settings").at("poseEstimation");
                    if (state["camera"]["id"] == command.at("cameraId"))
                        state["vision"]["settings"]["poseEstimation"] = command.at("settings").at("poseEstimation");
                }
                server.publish(state);
                server.publishCameraTelemetry(
                    command.at("cameraId").get<std::string>(),
                    {{"metrics", {{"fps", 30}, {"latencyMs", 2}, {"framesProcessed", 4242}}},
                     {"vision", vision}});
            }
            if (command.at("type") == "restartSoftware")
                running = false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    if (realtime)
        realtime->stop();
    worker.request_stop();
}
