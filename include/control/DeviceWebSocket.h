#pragma once

#include <chrono>
#include <filesystem>
#include <functional>
#include <mutex>
#include <nlohmann/json.hpp>
#include <stop_token>
#include <string>
#include <unordered_map>
#include <vector>

#include "control/LogService.h"

enum ServerMessageType {
    ACK,
    PARSE_ERROR,
    STATE_UPDATE,
};

enum ClientMessageType {
    RESYNC_REQUEST,
    SUBSCRIBE_CAMERA,
    GET_LOGS,
    SUBSCRIBE_LOGS,
    UNSUBSCRIBE_LOGS,
    IMPORT_SETTINGS,
    UPDATE_CAMERA_SETTINGS,
    UPDATE_DETECTION_SETTINGS,
    ACTIVATE_CAMERA,
    DEACTIVATE_CAMERA,
    EXPORT_SETTINGS,
    UPDATE_GLOBAL_SETTINGS,
    SET_CAMERA_DISPLAY_NAME,
    RESTART_SOFTWARE,
    REBOOT_DEVICE,
    FACTORY_RESET
};

class DeviceWebSocket {
public:
    explicit DeviceWebSocket(std::filesystem::path webRoot, int port);
    ~DeviceWebSocket() = default;

    void run(std::stop_token stopToken);
    void publish(nlohmann::json state);
    void publishCameraTelemetry(const std::string& cameraId, const nlohmann::json& snapshot);
    bool hasCameraSubscribers(const std::string& cameraId) const;
    void respond(nlohmann::json message);
    std::vector<nlohmann::json> takeCommands();
    void pollLogs();

#ifdef GOATVISION_WEBSOCKET_TESTING
    void stallEventLoopForTesting();
#endif

private:
    std::filesystem::path webRoot;
    int port;
    std::mutex stateMutex;
    std::mutex commandMutex;
    std::mutex loopMutex;
    mutable std::mutex subscriptionMutex;
    nlohmann::json latestState;
    std::vector<nlohmann::json> commands;
    std::unordered_map<std::string, size_t> cameraSubscribers;
    std::unordered_map<std::string, std::string> pendingCameraTelemetry;
    void* loop = nullptr;
    std::function<void(const std::string&)> broadcast;
    std::function<void(const std::string&, const std::string&)> broadcastCameraTelemetry;
    std::function<void()> logPoll;
    std::chrono::steady_clock::time_point lastLogPoll{};
    LogService logs;
};
