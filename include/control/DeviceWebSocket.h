#pragma once

#if defined(_WIN32)
#include <winsock2.h>
#endif

#include <WebSocket.h>

#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <nlohmann/json.hpp>
#include <optional>
#include <stop_token>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "control/LogService.h"
#include "pipeline/PipelineProfiling.h"

enum class ServerMessageType {
    ACK,
    PARSE_ERROR,
    STATE_UPDATE,
    SETTINGS_ARCHIVE,
    CAMERA_TELEMETRY,
    LOG_PAGE,
    LOG_LIVE,
    REPLAYS,
    REPLAY_DATA,
};

enum class ClientMessageType {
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
    FACTORY_RESET,
    UPDATE_CAMERA_CALIBRATION,
    SET_ROBOT_TO_CAMERA,
    LIST_REPLAYS,
    RECORD_REPLAY,
    GET_REPLAY,
    DELETE_REPLAY,
};

class DeviceWebSocket {
private:
    struct SocketData {
        std::string selectedCameraId;
        bool subscribedToLogs = false;
        std::string logGeneration;
        uint64_t logCursor = 0;
        std::shared_ptr<bool> alive = std::make_shared<bool>(true);
    };

    using Socket = uWS::WebSocket<false, true, SocketData>;

public:
    struct ClientMessage {
        std::string id;
        ClientMessageType type;
        Socket* socket;
        nlohmann::json payload;
        std::shared_ptr<bool> alive;

        void respond(bool success, const std::optional<std::string>& error = std::nullopt) const;
        void respondSuccessAndSend(const nlohmann::json& message) const;
        void send(const nlohmann::json& message) const;
        void respondReplay(const nlohmann::json& replay) const;

    private:
        friend class DeviceWebSocket;

        DeviceWebSocket* parent = nullptr;

        ClientMessage(DeviceWebSocket* parent, Socket* socket, ClientMessageType type,
                      const std::string& id, const nlohmann::json& payload)
            : id(id),
              type(type),
              socket(socket),
              payload(payload),
              alive(socket->getUserData()->alive),
              parent(parent) {}
    };

    explicit DeviceWebSocket(std::filesystem::path webRoot, int port);
    ~DeviceWebSocket() = default;

    void run(std::stop_token stopToken);
    void broadcastState(nlohmann::json state);
    void broadcastCameraTelemetry(const std::string& cameraId, const nlohmann::json& snapshot);
    bool hasCameraSubscribers(const std::string& cameraId) const;
    std::vector<ClientMessage> takeClientMessages();
    void pollLogs();
    void setProfiling(std::shared_ptr<pipeline_profiling::Aggregate> value);

#ifdef GOATVISION_WEBSOCKET_TESTING
    void stallEventLoopForTesting();
#endif

private:
    std::filesystem::path webRoot;
    int port;
    std::mutex stateMutex;
    std::mutex messageMutex;
    std::mutex loopMutex;
    std::mutex profilingMutex;
    std::shared_ptr<pipeline_profiling::Aggregate> profiling;
    mutable std::mutex subscriptionMutex;
    nlohmann::json latestState;
    std::vector<ClientMessage> clientMessages;
    std::unordered_map<std::string, size_t> cameraSubscribers;
    std::unordered_map<std::string, std::string> pendingCameraTelemetry;
    void* loop = nullptr;
    std::thread::id eventThread;
    std::function<void(const std::string&)> broadcast;
    std::function<void(const std::string&, const std::string&)> broadcastCameraData;
    std::function<void()> logPoll;
    std::chrono::steady_clock::time_point lastLogPoll{};
    LogService logs;

    std::string encodeMessage(const nlohmann::json& message);
    nlohmann::json finalizeMessage(const nlohmann::json& messageDraft);
    void sendMessage(Socket* socket, const nlohmann::json& messageDraft);
    void dispatch(std::function<void()> action);
    void sendToClient(Socket* socket, std::shared_ptr<bool> alive, nlohmann::json message);
    void sendParseError(Socket* socket, const std::string& message);
    void sendAck(Socket* socket, const std::string& id, bool success,
                 const std::optional<std::string>& error = std::nullopt);
};
