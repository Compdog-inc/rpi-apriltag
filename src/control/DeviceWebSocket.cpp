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

#include "aio/AsyncFileStreamer.h"
#include "logger.h"

#include <nanoid/nanoid.h>

namespace
{
    struct SocketData
    {
        std::string selectedCameraId;
        bool logs = false;
        std::string logGeneration;
        uint64_t logCursor = 0;
    };

    using Socket = uWS::WebSocket<false, true, SocketData>;

    nlohmann::json stateMessage(const nlohmann::json &state)
    {
        return {{"type", ServerMessageType::STATE_UPDATE}, {"id", nanoid::generate(8)}};
    }

    std::string encodeMessage(const nlohmann::json &message)
    {
        const auto bytes = nlohmann::json::to_msgpack(message);
        return {bytes.begin(), bytes.end()};
    }

    void sendMessage(Socket *socket, const nlohmann::json &message)
    {
        socket->send(encodeMessage(message), uWS::OpCode::BINARY);
    }
}

void DeviceWebSocket::publishCameraTelemetry(
    const std::string &cameraId, const nlohmann::json &snapshot)
{
    if (!hasCameraSubscribers(cameraId))
        return;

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
    if (loop != nullptr)
    {
        auto [pending, inserted] = pendingCameraTelemetry.insert_or_assign(cameraId, std::move(payload));
        (void)pending;
        if (!inserted)
            return;
        static_cast<uWS::Loop *>(loop)->defer([this, cameraId]
                                              {
                                                 std::string latest;
                                                 {
                                                     std::lock_guard lock(loopMutex);
                                                     const auto pending = pendingCameraTelemetry.find(cameraId);
                                                     if (pending == pendingCameraTelemetry.end())
                                                         return;
                                                     latest = std::move(pending->second);
                                                     pendingCameraTelemetry.erase(pending);
                                                 }
                                                 if (broadcastCameraTelemetry)
                                                     broadcastCameraTelemetry(cameraId, latest); });
    }
}

bool DeviceWebSocket::hasCameraSubscribers(const std::string &cameraId) const
{
    std::lock_guard lock(subscriptionMutex);
    return cameraSubscribers.contains(cameraId);
}

DeviceWebSocket::DeviceWebSocket(std::filesystem::path webRoot, int port)
    : webRoot(std::move(webRoot)), port(port), logs(Logger::logFilePath())
{
}

void DeviceWebSocket::run(std::stop_token stopToken)
{
    auto logger = Logger::get("WebSocket");
    std::vector<Socket *> clients;
    AsyncFileStreamer fileStreamer(webRoot);

    uWS::App app;
    uWS::Loop *eventLoop = uWS::Loop::get();
    {
        std::lock_guard lock(loopMutex);
        loop = eventLoop;
    }
    std::stop_callback stopOnRequest(stopToken, [eventLoop, &app]
                                     { eventLoop->defer([&app]
                                                        { app.close(); }); });

    broadcast = [&clients](const std::string &message)
    {
        for (Socket *client : clients)
        {
            client->send(message, uWS::OpCode::BINARY);
        }
    };

    broadcastCameraTelemetry = [&clients](const std::string &cameraId, const std::string &message)
    {
        for (Socket *client : clients)
        {
            if (client->getUserData()->selectedCameraId == cameraId && client->getBufferedAmount() == 0)
                client->send(message, uWS::OpCode::BINARY);
        }
    };

    logPoll = [this, &clients]
    {
        for (auto *client : clients)
        {
            auto &data = *client->getUserData();
            if (!data.logs)
                continue;
            try
            {
                const auto update = logs.live(data.logGeneration, data.logCursor);
                data.logGeneration = update.at("generation").get<std::string>();
                data.logCursor = update.at("cursor").get<uint64_t>();
                if (update.at("reset").get<bool>() || !update.at("lines").empty())
                    sendMessage(client, update);
            }
            catch (const std::exception &error)
            {
                sendMessage(client, {{"type", "error"}, {"message", error.what()}});
            }
        }
    };

    const auto updateSubscription = [this](Socket *socket, std::string cameraId)
    {
        SocketData *data = socket->getUserData();
        std::lock_guard lock(subscriptionMutex);
        if (data->selectedCameraId == cameraId)
            return;

        if (!data->selectedCameraId.empty())
        {
            auto previous = cameraSubscribers.find(data->selectedCameraId);
            if (previous != cameraSubscribers.end() && --previous->second == 0)
                cameraSubscribers.erase(previous);
        }
        data->selectedCameraId = std::move(cameraId);
        if (!data->selectedCameraId.empty())
            ++cameraSubscribers[data->selectedCameraId];
    };

    app.ws<SocketData>("/ws", {
                                  .compression = uWS::CompressOptions::DISABLED,
                                  .maxPayloadLength = 1024 * 1024,
                                  .idleTimeout = 60,
                                  .open = [this, &clients](Socket *socket)
                                  {
                                      clients.push_back(socket);
                                      nlohmann::json state;
                                      {
                                          std::lock_guard lock(stateMutex);
                                          state = latestState;
                                      }
                                      if (!state.is_null())
                                      {
                                          sendMessage(socket, stateMessage(state));
                                      } },
                                  .message = [this, &updateSubscription](Socket *socket, std::string_view payload, uWS::OpCode opcode)
                                  {
                                      if (opcode != uWS::OpCode::BINARY)
                                      {
                                          sendMessage(socket, {{"type", ServerMessageType::PARSE_ERROR}, {"message", "Expected a binary MessagePack message."}, {"id", nanoid::generate(8)}});
                                          return;
                                      }
                                      try
                                      {
                                          const nlohmann::json message = nlohmann::json::from_msgpack(payload.begin(), payload.end());
                                          if (!message.is_object() || !message.contains("type") || !message["type"].is_string())
                                          {
                                              sendMessage(socket, {{"type", ServerMessageType::PARSE_ERROR}, {"message", "Expected a message type."}, {"id", nanoid::generate(8)}});
                                              return;
                                          }

                                          const std::string type = message["type"].get<std::string>();
                                          if (type == "getState")
                                          {
                                              nlohmann::json state;
                                              {
                                                  std::lock_guard lock(stateMutex);
                                                  state = latestState;
                                              }
                                              if (!state.is_null())
                                              {
                                                  sendMessage(socket, stateMessage(state));
                                              }
                                              return;
                                          }

                                          if (type == "subscribeCamera")
                                          {
                                              if (!message.contains("requestId") || !message["requestId"].is_string() ||
                                                  !message.contains("cameraId") || !message["cameraId"].is_string())
                                              {
                                                  sendMessage(socket, {{"type", ServerMessageType::PARSE_ERROR}, {"message", "subscribeCamera requires requestId and cameraId."}, {"id", nanoid::generate(8)}});
                                                  return;
                                              }

                                              updateSubscription(
                                                  socket, message["cameraId"].get<std::string>());
                                              sendMessage(socket, {
                                                  {"type", ServerMessageType::ACK},
                                                  {"requestId", message["requestId"]},
                                                  {"ok", true}});
                                              return;
                                          }

                                          if (type == "getLogs" || type == "subscribeLogs" || type == "unsubscribeLogs")
                                          {
                                              if (!message.contains("requestId") || !message.at("requestId").is_string())
                                              {
                                                  sendMessage(socket, {{"type", ServerMessageType::PARSE_ERROR}, {"message", "Log requests require a requestId."}, {"id", nanoid::generate(8)}});
                                                  return;
                                              }
                                              try
                                              {
                                                  auto &data = *socket->getUserData();
                                                  if (type == "getLogs")
                                                  {
                                                      sendMessage(socket, logs.page(message));
                                                      return;
                                                  }
                                                  if (type == "subscribeLogs")
                                                  {
                                                      data.logs = true;
                                                      data.logGeneration = message.value("generation", logs.generation());
                                                      data.logCursor = message.contains("cursor") ? message.at("cursor").get<uint64_t>() : logs.size();
                                                  }
                                                  else
                                                      data.logs = false;
                                                  sendMessage(socket, {{"type", ServerMessageType::ACK}, {"requestId", message.at("requestId")}, {"ok", true}});
                                              }
                                              catch (const std::exception &error)
                                              {
                                                  sendMessage(socket, {{"type", ServerMessageType::PARSE_ERROR}, {"requestId", message.at("requestId")}, {"message", error.what()}, {"id", nanoid::generate(8)}});
                                              }
                                              return;
                                          }

                                          const bool changesSettings =
                                              type == "setCameraSettings" || type == "setDetectionSettings";
                                          const bool changesActivation =
                                              type == "activateCamera" || type == "deactivateCamera";
                                          const bool importsSettings = type == "importSettings";
                                          const bool archive = type == "exportSettingsArchive" || type == "importSettingsArchive";
                                          const bool global = type == "setGlobalSettings";
                                          const bool renamesCamera = type == "renameCamera";
                                          const bool maintenanceAction =
                                              type == "restartSoftware" || type == "rebootDevice" || type == "factoryReset";
                                          const bool changesRobotSerialPort = type == "setRobotSerialPort";
                                          const std::string requestId =
                                              message.contains("requestId") && message["requestId"].is_string()
                                                  ? message["requestId"].get<std::string>() : std::string{};
                                          if (!changesSettings && !changesActivation &&
                                              !importsSettings && !maintenanceAction && !renamesCamera && !changesRobotSerialPort &&
                                              !archive && !global)
                                          {
                                              sendMessage(socket, {
                                                  {"type", "error"},
                                                  {"requestId", requestId},
                                                  {"message", "Unknown request type."}});
                                              return;
                                          }

                                          if (!message.contains("requestId") || !message["requestId"].is_string() ||
                                              ((!importsSettings && !maintenanceAction && !changesRobotSerialPort && !archive && !global) &&
                                               (!message.contains("cameraId") || !message["cameraId"].is_string())) ||
                                              ((changesSettings || importsSettings || global) &&
                                               (!message.contains("settings") || !message["settings"].is_object())) ||
                                              (type == "importSettingsArchive" &&
                                               (!message.contains("archive") || !message["archive"].is_binary())) ||
                                              (renamesCamera &&
                                               (!message.contains("name") || !message["name"].is_string())))
                                          {
                                              sendMessage(socket, {
                                                  {"type", ServerMessageType::PARSE_ERROR},
                                                  {"requestId", requestId},
                                                  {"message", "This request is missing a required requestId, cameraId, or settings object."}, {"id", nanoid::generate(8)}});
                                              return;
                                          }

                                          {
                                              std::lock_guard lock(commandMutex);
                                              commands.push_back(message);
                                          }
                                      }
                                      catch (const nlohmann::json::exception &)
                                      {
                                          sendMessage(socket, {{"type", ServerMessageType::PARSE_ERROR}, {"message", "Invalid MessagePack message."}, {"id", nanoid::generate(8)}});
                                      } },
                                  .close = [&clients, &updateSubscription](Socket *socket, int, std::string_view)
                                  {
                                      updateSubscription(socket, {});
                                      clients.erase(std::remove(clients.begin(), clients.end(), socket), clients.end()); },
                              })
        .get("/*", [&fileStreamer, logger](auto *response, auto *request)
             {
                 logger->trace("Serving file: {}", request->getUrl());
                 fileStreamer.streamFile(response, request); })
        .head("/*", [&fileStreamer, logger](auto *response, auto *request)
              {
                  logger->trace("Serving file (HEAD): {}", request->getUrl());
                  fileStreamer.headFile(response, request); })
        .listen(port, [listenPort = port, logger](auto *token)
                {
                    if (token)
                    {
                        logger->info("Serving the frontend and WebSocket API on port {}", listenPort);
                    }
                    else
                    {
                        logger->error("Unable to listen on port {}", listenPort);
                    } })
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

void DeviceWebSocket::publish(nlohmann::json state)
{
    state["protocolVersion"] = 1;
    const auto clearTargets = [](nlohmann::json &vision)
    {
        if (!vision.is_object())
            return;
        if (vision.contains("targets"))
            vision["targets"] = nlohmann::json::array();
    };
    if (state.contains("cameras") && state["cameras"].is_array())
    {
        for (nlohmann::json &camera : state["cameras"])
        {
            if (camera.is_object() && camera.contains("vision"))
                clearTargets(camera["vision"]);
        }
    }
    if (state.contains("vision"))
        clearTargets(state["vision"]);
    const std::string message = encodeMessage(stateMessage(state));
    {
        std::lock_guard lock(stateMutex);
        latestState = std::move(state);
    }

    std::lock_guard lock(loopMutex);
    if (loop != nullptr)
    {
        static_cast<uWS::Loop *>(loop)->defer([this, message]
                                              {
                                                 if (broadcast)
                                                     broadcast(message); });
    }
}

void DeviceWebSocket::respond(nlohmann::json message)
{
    const std::string payload = encodeMessage(message);
    std::lock_guard lock(loopMutex);
    if (loop != nullptr)
    {
        static_cast<uWS::Loop *>(loop)->defer([this, payload]
                                              {
                                                 if (broadcast)
                                                     broadcast(payload); });
    }
}

std::vector<nlohmann::json> DeviceWebSocket::takeCommands()
{
    std::lock_guard lock(commandMutex);
    std::vector<nlohmann::json> pending;
    pending.swap(commands);
    return pending;
}

void DeviceWebSocket::pollLogs()
{
    std::lock_guard lock(loopMutex);
    const auto now = std::chrono::steady_clock::now();
    if (loop && now - lastLogPoll >= std::chrono::milliseconds(250))
    {
        lastLogPoll = now;
        static_cast<uWS::Loop *>(loop)->defer([this]
                                              { if (logPoll) logPoll(); });
    }
}

#ifdef GOATVISION_WEBSOCKET_TESTING
void DeviceWebSocket::stallEventLoopForTesting()
{
    auto started = std::make_shared<std::promise<void>>();
    auto ready = started->get_future();
    {
        std::lock_guard lock(loopMutex);
        static_cast<uWS::Loop *>(loop)->defer([started]
                                              {
                                                 started->set_value();
                                                 std::this_thread::sleep_for(std::chrono::seconds(1)); });
    }
    ready.wait();
}
#endif
