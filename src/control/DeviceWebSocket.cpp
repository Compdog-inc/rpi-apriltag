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

std::string DeviceWebSocket::encodeMessage(const nlohmann::json& message) {
    const auto bytes = nlohmann::json::to_msgpack(message);
    return {bytes.begin(), bytes.end()};
}

nlohmann::json DeviceWebSocket::finalizeMessage(const nlohmann::json& messageDraft) {
    auto message = messageDraft;
    if (!message.contains("id")) message["id"] = nanoid::generate(8);
    return message;
}

void DeviceWebSocket::sendMessage(Socket* socket, const nlohmann::json& messageDraft) {
    socket->send(encodeMessage(finalizeMessage(messageDraft)), uWS::OpCode::BINARY);
}

void DeviceWebSocket::dispatch(std::function<void()> action) {
    std::lock_guard lock(loopMutex);
    if (!loop) return;
    if (std::this_thread::get_id() == eventThread)
        action();
    else
        static_cast<uWS::Loop*>(loop)->defer(std::move(action));
}

void DeviceWebSocket::sendToClient(Socket* socket, std::shared_ptr<bool> alive,
                                   nlohmann::json message) {
    dispatch([this, socket, alive = std::move(alive), message = std::move(message)]() mutable {
        if (alive && *alive) sendMessage(socket, message);
    });
}

void DeviceWebSocket::sendParseError(Socket* socket, const std::string& message) {
    sendMessage(socket, {{"type", ServerMessageType::PARSE_ERROR}, {"message", message}});
}

void DeviceWebSocket::sendAck(Socket* socket, const std::string& id, bool success,
                              const std::optional<std::string>& error) {
    auto message =
        nlohmann::json({{"type", ServerMessageType::ACK}, {"id", id}, {"success", success}});
    if (!success && error.has_value()) message["error"] = *error;
    sendMessage(socket, message);
}

void DeviceWebSocket::broadcastCameraTelemetry(const std::string& cameraId,
                                               const nlohmann::json& snapshot) {
    if (!hasCameraSubscribers(cameraId)) return;
    const auto start = std::chrono::steady_clock::now();
    std::shared_ptr<pipeline_profiling::Aggregate> profiler;
    {
        std::lock_guard lock(profilingMutex);
        profiler = profiling;
    }

    nlohmann::json message = {
        {"type", ServerMessageType::CAMERA_TELEMETRY},
        {"cameraId", cameraId},
        {"metrics", snapshot.value("metrics", nlohmann::json::object())},
        {"targets", snapshot.value("targets", nlohmann::json::array())},
        {"rawRobotPose", snapshot.value("rawRobotPose", nlohmann::json(nullptr))},
    };
    if (snapshot.contains("robotPose") && snapshot.at("robotPose").is_object()) {
        const auto& raw = snapshot.at("robotPose");
        nlohmann::json pose = nlohmann::json::object();
        for (const char* key : {"x", "y", "z", "roll", "pitch", "yaw"})
            if (raw.contains(key)) pose[key] = raw.at(key);
        message["robotPose"] = {{"pose", std::move(pose)},
                                {"usedTags", raw.value("usedTags", nlohmann::json::array())}};
        if (raw.contains("sourceCameraId")) message["sourceCameraId"] = raw.at("sourceCameraId");
    } else if (snapshot.contains("robotPose"))
        message["robotPose"] = snapshot.at("robotPose");
    if (snapshot.contains("sourceCameraId"))
        message["sourceCameraId"] = snapshot.at("sourceCameraId");
    std::string payload = encodeMessage(finalizeMessage(message));
    std::lock_guard lock(loopMutex);
    if (loop != nullptr) {
        auto [pending, inserted] =
            pendingCameraTelemetry.insert_or_assign(cameraId, std::move(payload));
        (void)pending;
        if (!inserted) {
            if (profiler)
                profiler->addService(
                    pipeline_profiling::WebSocket,
                    pipeline_profiling::milliseconds(start, std::chrono::steady_clock::now()));
            return;
        }
        static_cast<uWS::Loop*>(loop)->defer([this, cameraId, profiler] {
            std::string latest;
            {
                std::lock_guard lock(loopMutex);
                const auto pending = pendingCameraTelemetry.find(cameraId);
                if (pending == pendingCameraTelemetry.end()) return;
                latest = std::move(pending->second);
                pendingCameraTelemetry.erase(pending);
            }
            const auto sendStart = std::chrono::steady_clock::now();
            if (broadcastCameraData) broadcastCameraData(cameraId, latest);
            if (profiler)
                profiler->addService(
                    pipeline_profiling::WebSocket,
                    pipeline_profiling::milliseconds(sendStart, std::chrono::steady_clock::now()));
        });
    }
    if (profiler)
        profiler->addService(
            pipeline_profiling::WebSocket,
            pipeline_profiling::milliseconds(start, std::chrono::steady_clock::now()));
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
        eventThread = std::this_thread::get_id();
    }
    std::stop_callback stopOnRequest(
        stopToken, [eventLoop, &app] { eventLoop->defer([&app] { app.close(); }); });

    broadcast = [&clients](const std::string& message) {
        for (Socket* client : clients) {
            client->send(message, uWS::OpCode::BINARY);
        }
    };

    broadcastCameraData = [&clients](const std::string& cameraId, const std::string& message) {
        for (Socket* client : clients) {
            if (client->getUserData()->selectedCameraId == cameraId &&
                client->getBufferedAmount() == 0)
                client->send(message, uWS::OpCode::BINARY);
        }
    };

    logPoll = [this, &clients] {
        for (auto* client : clients) {
            auto& data = *client->getUserData();
            if (!data.subscribedToLogs) continue;
            try {
                const auto update = logs.live(data.logGeneration, data.logCursor);
                data.logGeneration = update.at("generation").get<std::string>();
                data.logCursor = update.at("cursor").get<uint64_t>();
                if (update.at("reset").get<bool>() || !update.at("lines").empty())
                    sendMessage(client, update);
            } catch (const std::exception& error) {
                sendParseError(client, error.what());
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
                           state["type"] = ServerMessageType::STATE_UPDATE;
                           sendMessage(socket, state);
                       }
                   },
               .message =
                   [this, &updateSubscription](Socket* socket, std::string_view payload,
                                               uWS::OpCode opcode) {
                       if (opcode != uWS::OpCode::BINARY) {
                           socket->close();
                           return;
                       }
                       try {
                           const nlohmann::json message =
                               nlohmann::json::from_msgpack(payload.begin(), payload.end());
                           if (!message.is_object() || !message.contains("type") ||
                               !message["type"].is_number_integer() ||
                               message["type"].get<int>() < 0 ||
                               message["type"].get<int>() >
                                   static_cast<int>(ClientMessageType::DELETE_REPLAY)) {
                               sendParseError(socket, "Invalid message type.");
                               return;
                           }

                           if (!message.contains("id") || !message["id"].is_string()) {
                               sendParseError(socket, "Message requires an id.");
                               return;
                           }

                           const std::string id = message["id"].get<std::string>();

                           const ClientMessageType type = message["type"].get<ClientMessageType>();

                           switch (type) {
                           case ClientMessageType::RESYNC_REQUEST: {
                               nlohmann::json state;
                               {
                                   std::lock_guard lock(stateMutex);
                                   state = latestState;
                               }
                               if (!state.is_null()) {
                                   state["type"] = ServerMessageType::STATE_UPDATE;
                                   sendMessage(socket, state);
                               }
                               sendAck(socket, id, true);
                           } break;
                           case ClientMessageType::SUBSCRIBE_CAMERA: {
                               if (!message.contains("cameraId") ||
                                   !message["cameraId"].is_string()) {
                                   sendAck(socket, id, false, "subscribeCamera requires cameraId.");
                               } else {
                                   updateSubscription(socket,
                                                      message["cameraId"].get<std::string>());
                                   sendAck(socket, id, true);
                               }
                           } break;
                           case ClientMessageType::GET_LOGS: {
                               try {
                                   sendMessage(socket, logs.page(message));
                                   sendAck(socket, id, true);
                               } catch (const std::exception& error) {
                                   sendAck(socket, id, false, error.what());
                               }
                           } break;
                           case ClientMessageType::SUBSCRIBE_LOGS: {
                               try {
                                   auto& data = *socket->getUserData();
                                   data.subscribedToLogs = true;
                                   data.logGeneration =
                                       message.value("generation", logs.generation());
                                   data.logCursor = message.contains("cursor")
                                                        ? message.at("cursor").get<uint64_t>()
                                                        : logs.size();
                                   sendAck(socket, id, true);
                               } catch (const std::exception& error) {
                                   sendAck(socket, id, false, error.what());
                               }
                           } break;
                           case ClientMessageType::UNSUBSCRIBE_LOGS: {
                               try {
                                   auto& data = *socket->getUserData();
                                   data.subscribedToLogs = false;
                                   sendAck(socket, id, true);
                               } catch (const std::exception& error) {
                                   sendAck(socket, id, false, error.what());
                               }
                           } break;
                           default: {
                               std::lock_guard lock(messageMutex);
                               clientMessages.push_back(
                                   ClientMessage(this, socket, type, id, message));
                           } break;
                           }
                       } catch (const nlohmann::json::exception&) {
                           sendParseError(socket, "Invalid MessagePack message.");
                       }
                   },
               .close =
                   [&clients, &updateSubscription](Socket* socket, int, std::string_view) {
                       *socket->getUserData()->alive = false;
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
    broadcastCameraData = {};
    logPoll = {};
    {
        std::lock_guard lock(loopMutex);
        loop = nullptr;
        pendingCameraTelemetry.clear();
    }
}

void DeviceWebSocket::broadcastState(nlohmann::json state) {
    const auto start = std::chrono::steady_clock::now();
    std::shared_ptr<pipeline_profiling::Aggregate> profiler;
    {
        std::lock_guard lock(profilingMutex);
        profiler = profiling;
    }
    nlohmann::json messageObject = state;
    messageObject["type"] = ServerMessageType::STATE_UPDATE;
    const std::string message = encodeMessage(finalizeMessage(messageObject));

    {
        std::lock_guard lock(stateMutex);
        latestState = std::move(state);
    }

    std::lock_guard lock(loopMutex);
    if (loop != nullptr) {
        static_cast<uWS::Loop*>(loop)->defer([this, message, profiler] {
            const auto sendStart = std::chrono::steady_clock::now();
            if (broadcast) broadcast(message);
            if (profiler)
                profiler->addService(
                    pipeline_profiling::WebSocket,
                    pipeline_profiling::milliseconds(sendStart, std::chrono::steady_clock::now()));
        });
    }
    if (profiler)
        profiler->addService(
            pipeline_profiling::WebSocket,
            pipeline_profiling::milliseconds(start, std::chrono::steady_clock::now()));
}

void DeviceWebSocket::setProfiling(std::shared_ptr<pipeline_profiling::Aggregate> value) {
    std::lock_guard lock(profilingMutex);
    profiling = std::move(value);
}

std::vector<DeviceWebSocket::ClientMessage> DeviceWebSocket::takeClientMessages() {
    std::lock_guard lock(messageMutex);
    std::vector<ClientMessage> pending;
    pending.swap(clientMessages);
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

void DeviceWebSocket::ClientMessage::respond(bool success,
                                             const std::optional<std::string>& error) const {
    if (socket) {
        nlohmann::json message = {
            {"type", ServerMessageType::ACK}, {"id", id}, {"success", success}};
        if (!success && error) message["error"] = *error;
        parent->sendToClient(socket, alive, std::move(message));
    }
}

void DeviceWebSocket::ClientMessage::respondSuccessAndSend(const nlohmann::json& message) const {
    if (socket) {
        respond(true);
        parent->sendToClient(socket, alive, message);
    }
}

void DeviceWebSocket::ClientMessage::send(const nlohmann::json& message) const {
    if (socket) parent->sendToClient(socket, alive, message);
}

void DeviceWebSocket::ClientMessage::respondReplay(const nlohmann::json& replay) const {
    if (socket) {
        auto message = replay;
        message["type"] = ServerMessageType::ACK;
        message["id"] = id;
        message["success"] = true;
        parent->sendToClient(socket, alive, std::move(message));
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
