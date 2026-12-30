#include "control/DeviceWebSocket.h"

#include <App.h>

#include <algorithm>
#include <functional>
#include <string_view>

#ifdef GOATVISION_WEBSOCKET_TESTING
#include <chrono>
#include <future>
#include <memory>
#include <thread>
#endif

#include <nanoid/nanoid.h>

#include "aio/AsyncFileStreamer.h"
#include "logger.h"

namespace {
    struct SocketData {
        std::string selectedCameraId;
        bool logs = false;
        std::string logGeneration;
        uint64_t logCursor = 0;
    };

    using Socket = uWS::WebSocket<false, true, SocketData>;

    std::string encodeMessage(const nlohmann::json& message) {
        const auto bytes = nlohmann::json::to_msgpack(message);
        return {bytes.begin(), bytes.end()};
    }

    nlohmann::json finalizeMessage(const nlohmann::json& messageDraft) {
        auto message = messageDraft;
        if (!message.contains("id")) message["id"] = nanoid::generate(8);
        return message;
    }

    void sendMessage(Socket* socket, const nlohmann::json& messageDraft) {
        socket->send(encodeMessage(finalizeMessage(messageDraft)), uWS::OpCode::BINARY);
    }

    void sendParseError(Socket* socket, const std::string& message) {
        sendMessage(socket, {{"type", ServerMessageType::PARSE_ERROR}, {"message", message}});
    }

    void sendAck(Socket* socket, const std::string& id, bool success,
                 const std::optional<std::string>& error = std::nullopt) {
        auto message =
            nlohmann::json({{"type", ServerMessageType::ACK}, {"id", id}, {"success", success}});
        if (!success && error.has_value()) message["error"] = *error;
        sendMessage(socket, message);
    }
}  // namespace

void DeviceWebSocket::publishCameraTelemetry(const std::string& cameraId,
                                             const nlohmann::json& snapshot) {
    if (!hasCameraSubscribers(cameraId)) return;

    const nlohmann::json vision = snapshot.value("vision", nlohmann::json::object());
    const nlohmann::json message = {
        {"type", "cameraTelemetry"},
        {"cameraId", cameraId},
        {"metrics", snapshot.value("metrics", nlohmann::json::object())},
        {"vision",
         {
             {"targets", vision.value("targets", nlohmann::json::array())},
             {"robotPose", vision.value("robotPose", nlohmann::json(nullptr))},
             {"rawRobotPose", vision.value("rawRobotPose", nlohmann::json(nullptr))},
         }},
    };
    std::string payload = encodeMessage(message);
    std::lock_guard lock(loopMutex);
    if (loop != nullptr) {
        auto [pending, inserted] =
            pendingCameraTelemetry.insert_or_assign(cameraId, std::move(payload));
        (void)pending;
        if (!inserted) return;
        static_cast<uWS::Loop*>(loop)->defer([this, cameraId] {
            std::string latest;
            {
                std::lock_guard lock(loopMutex);
                const auto pending = pendingCameraTelemetry.find(cameraId);
                if (pending == pendingCameraTelemetry.end()) return;
                latest = std::move(pending->second);
                pendingCameraTelemetry.erase(pending);
            }
            if (broadcastCameraTelemetry) broadcastCameraTelemetry(cameraId, latest);
        });
    }
}

bool DeviceWebSocket::hasCameraSubscribers(const std::string& cameraId) const {
    std::lock_guard lock(subscriptionMutex);
    return cameraSubscribers.contains(cameraId);
}

DeviceWebSocket::DeviceWebSocket(std::filesystem::path webRoot, int port)
    : webRoot(std::move(webRoot)), port(port), logs(Logger::logFilePath()) {}

void DeviceWebSocket::run(std::stop_token stopToken) {
    auto logger = Logger::get("WebSocket");
    std::vector<Socket*> clients;
    AsyncFileStreamer fileStreamer(webRoot);

    uWS::App app;
    uWS::Loop* eventLoop = uWS::Loop::get();
    {
        std::lock_guard lock(loopMutex);
        loop = eventLoop;
    }
    std::stop_callback stopOnRequest(
        stopToken, [eventLoop, &app] { eventLoop->defer([&app] { app.close(); }); });

    broadcast = [&clients](const std::string& message) {
        for (Socket* client : clients) {
            client->send(message, uWS::OpCode::BINARY);
        }
    };

    broadcastCameraTelemetry = [&clients](const std::string& cameraId, const std::string& message) {
        for (Socket* client : clients) {
            if (client->getUserData()->selectedCameraId == cameraId &&
                client->getBufferedAmount() == 0)
                client->send(message, uWS::OpCode::BINARY);
        }
    };

    logPoll = [this, &clients] {
        for (auto* client : clients) {
            auto& data = *client->getUserData();
            if (!data.logs) continue;
            try {
                const auto update = logs.live(data.logGeneration, data.logCursor);
                data.logGeneration = update.at("generation").get<std::string>();
                data.logCursor = update.at("cursor").get<uint64_t>();
                if (update.at("reset").get<bool>() || !update.at("lines").empty())
                    sendMessage(client, update);
            } catch (const std::exception& error) {
                sendMessage(client, {{"type", "error"}, {"message", error.what()}});
            }
        }
    };

    const auto updateSubscription = [this](Socket* socket, std::string cameraId) {
        SocketData* data = socket->getUserData();
        std::lock_guard lock(subscriptionMutex);
        if (data->selectedCameraId == cameraId) return;

        if (!data->selectedCameraId.empty()) {
            auto previous = cameraSubscribers.find(data->selectedCameraId);
            if (previous != cameraSubscribers.end() && --previous->second == 0)
                cameraSubscribers.erase(previous);
        }
        data->selectedCameraId = std::move(cameraId);
        if (!data->selectedCameraId.empty()) ++cameraSubscribers[data->selectedCameraId];
    };

    app.ws<SocketData>(
           "/ws",
           {
               .compression = uWS::CompressOptions::DISABLED,
               .maxPayloadLength = 1024 * 1024,
               .idleTimeout = 60,
               .open =
                   [this, &clients](Socket* socket) {
                       clients.push_back(socket);
                       nlohmann::json state;
                       {
                           std::lock_guard lock(stateMutex);
                           state = latestState;
                       }
                       if (!state.is_null()) {
                           sendMessage(socket, {{"type", ServerMessageType::STATE_UPDATE},
                                                {"state", state}});
                       }
                   },
               .message =
                   [this, &updateSubscription](Socket* socket, std::string_view payload,
                                               uWS::OpCode opcode) {
                       if (opcode != uWS::OpCode::BINARY) {
                           socket->close();
                       }
                       try {
                           const nlohmann::json message =
                               nlohmann::json::from_msgpack(payload.begin(), payload.end());
                           if (!message.is_object() || !message.contains("type") ||
                               !message["type"].is_number_unsigned()) {
                               sendParseError(socket, "Invalid message type.");
                               return;
                           }

                           if (!message.contains("id") || !message["id"].is_string()) {
                               sendParseError(socket, "Message requires an id.");
                               return;
                           }

                           const std::string id = message["id"].get<std::string>();

                           const ClientMessageType type = message["type"].get<ClientMessageType>();
                           if (type == ClientMessageType::RESYNC_REQUEST) {
                               nlohmann::json state;
                               {
                                   std::lock_guard lock(stateMutex);
                                   state = latestState;
                               }
                               if (!state.is_null()) {
                                   sendMessage(socket, {{"type", ServerMessageType::STATE_UPDATE},
                                                        {"state", state}});
                               }
                               return;
                           }

                           if (type == ClientMessageType::SUBSCRIBE_CAMERA) {
                               if (!message.contains("cameraId") ||
                                   !message["cameraId"].is_string()) {
                                   sendAck(socket, id, false, "subscribeCamera requires cameraId.");
                                   return;
                               }

                               updateSubscription(socket, message["cameraId"].get<std::string>());
                               sendAck(socket, id, true);
                               return;
                           }

                           if (type == ClientMessageType::GET_LOGS ||
                               type == ClientMessageType::SUBSCRIBE_LOGS ||
                               type == ClientMessageType::UNSUBSCRIBE_LOGS) {
                               try {
                                   auto& data = *socket->getUserData();
                                   if (type == ClientMessageType::GET_LOGS) {
                                       sendMessage(socket, logs.page(message));
                                       return;
                                   }
                                   if (type == ClientMessageType::SUBSCRIBE_LOGS) {
                                       data.logs = true;
                                       data.logGeneration =
                                           message.value("generation", logs.generation());
                                       data.logCursor = message.contains("cursor")
                                                            ? message.at("cursor").get<uint64_t>()
                                                            : logs.size();
                                   } else
                                       data.logs = false;
                                   sendAck(socket, id, true);
                               } catch (const std::exception& error) {
                                   sendAck(socket, id, false, error.what());
                               }
                               return;
                           }

                           const bool changesSettings =
                               type == ClientMessageType::UPDATE_CAMERA_SETTINGS ||
                               type == ClientMessageType::UPDATE_DETECTION_SETTINGS;
                           const bool changesActivation =
                               type == ClientMessageType::ACTIVATE_CAMERA ||
                               type == ClientMessageType::DEACTIVATE_CAMERA;
                           const bool importsSettings = type == ClientMessageType::IMPORT_SETTINGS;
                           const bool archive = type == ClientMessageType::EXPORT_SETTINGS ||
                                                type == ClientMessageType::IMPORT_SETTINGS;
                           const bool global = type == ClientMessageType::UPDATE_GLOBAL_SETTINGS;
                           const bool renamesCamera =
                               type == ClientMessageType::SET_CAMERA_DISPLAY_NAME;
                           const bool maintenanceAction =
                               type == ClientMessageType::RESTART_SOFTWARE ||
                               type == ClientMessageType::REBOOT_DEVICE ||
                               type == ClientMessageType::FACTORY_RESET;
                           const bool changesRobotSerialPort =
                               type == ClientMessageType::UPDATE_GLOBAL_SETTINGS;

                           if (!changesSettings && !changesActivation && !importsSettings &&
                               !maintenanceAction && !renamesCamera && !changesRobotSerialPort &&
                               !archive && !global) {
                               sendAck(socket, id, false, "Unknown request type.");
                               return;
                           }

                           if (((!importsSettings && !maintenanceAction &&
                                 !changesRobotSerialPort && !archive && !global) &&
                                (!message.contains("cameraId") ||
                                 !message["cameraId"].is_string())) ||
                               ((changesSettings || importsSettings || global) &&
                                (!message.contains("settings") ||
                                 !message["settings"].is_object())) ||
                               (type == ClientMessageType::IMPORT_SETTINGS &&
                                (!message.contains("archive") ||
                                 !message["archive"].is_binary())) ||
                               (renamesCamera &&
                                (!message.contains("name") || !message["name"].is_string()))) {
                               sendAck(socket, id, false,
                                       "This request is missing a required cameraId or settings "
                                       "object.");
                               return;
                           }

                           {
                               std::lock_guard lock(commandMutex);
                               commands.push_back(message);
                           }
                       } catch (const nlohmann::json::exception&) {
                           sendParseError(socket, "Invalid MessagePack message.");
                       }
                   },
               .close =
                   [&clients, &updateSubscription](Socket* socket, int, std::string_view) {
                       updateSubscription(socket, {});
                       clients.erase(std::remove(clients.begin(), clients.end(), socket),
                                     clients.end());
                   },
           })
        .get("/*",
             [&fileStreamer, logger](auto* response, auto* request) {
                 logger->trace("Serving file: {}", request->getUrl());
                 fileStreamer.streamFile(response, request);
             })
        .head("/*",
              [&fileStreamer, logger](auto* response, auto* request) {
                  logger->trace("Serving file (HEAD): {}", request->getUrl());
                  fileStreamer.headFile(response, request);
              })
        .listen(port,
                [listenPort = port, logger](auto* token) {
                    if (token) {
                        logger->info("Serving the frontend and WebSocket API on port {}",
                                     listenPort);
                    } else {
                        logger->error("Unable to listen on port {}", listenPort);
                    }
                })
        .run();

    broadcast = {};
    broadcastCameraTelemetry = {};
    logPoll = {};
    {
        std::lock_guard lock(loopMutex);
        loop = nullptr;
        pendingCameraTelemetry.clear();
    }
}

void DeviceWebSocket::publish(nlohmann::json state) {
    state["protocolVersion"] = 1;
    const auto clearTargets = [](nlohmann::json& vision) {
        if (!vision.is_object()) return;
        if (vision.contains("targets")) vision["targets"] = nlohmann::json::array();
    };
    if (state.contains("cameras") && state["cameras"].is_array()) {
        for (nlohmann::json& camera : state["cameras"]) {
            if (camera.is_object() && camera.contains("vision")) clearTargets(camera["vision"]);
        }
    }
    if (state.contains("vision")) clearTargets(state["vision"]);
    const std::string message = encodeMessage(
        finalizeMessage({{"type", ServerMessageType::STATE_UPDATE}, {"state", state}}));
    {
        std::lock_guard lock(stateMutex);
        latestState = std::move(state);
    }

    std::lock_guard lock(loopMutex);
    if (loop != nullptr) {
        static_cast<uWS::Loop*>(loop)->defer([this, message] {
            if (broadcast) broadcast(message);
        });
    }
}

void DeviceWebSocket::respond(nlohmann::json message) {
    const std::string payload = encodeMessage(message);
    std::lock_guard lock(loopMutex);
    if (loop != nullptr) {
        static_cast<uWS::Loop*>(loop)->defer([this, payload] {
            if (broadcast) broadcast(payload);
        });
    }
}

std::vector<nlohmann::json> DeviceWebSocket::takeCommands() {
    std::lock_guard lock(commandMutex);
    std::vector<nlohmann::json> pending;
    pending.swap(commands);
    return pending;
}

void DeviceWebSocket::pollLogs() {
    std::lock_guard lock(loopMutex);
    const auto now = std::chrono::steady_clock::now();
    if (loop && now - lastLogPoll >= std::chrono::milliseconds(250)) {
        lastLogPoll = now;
        static_cast<uWS::Loop*>(loop)->defer([this] {
            if (logPoll) logPoll();
        });
    }
}

#ifdef GOATVISION_WEBSOCKET_TESTING
void DeviceWebSocket::stallEventLoopForTesting() {
    auto started = std::make_shared<std::promise<void>>();
    auto ready = started->get_future();
    {
        std::lock_guard lock(loopMutex);
        static_cast<uWS::Loop*>(loop)->defer([started] {
            started->set_value();
            std::this_thread::sleep_for(std::chrono::seconds(1));
        });
    }
    ready.wait();
}
#endif
