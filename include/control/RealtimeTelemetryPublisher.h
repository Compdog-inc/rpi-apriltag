#pragma once

#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>

class DeviceWebSocket;
class Pipeline;

class RealtimeTelemetryPublisher
{
public:
    explicit RealtimeTelemetryPublisher(DeviceWebSocket &webSocket);
    void add(const std::shared_ptr<Pipeline> &pipeline);
    void remove(const std::string &id);
    void clear();
    void stop();

private:
    void run(std::stop_token stopToken);

    DeviceWebSocket &webSocket;
    std::mutex mutex;
    std::condition_variable_any wakeup;
    std::unordered_map<std::string, std::shared_ptr<Pipeline>> pipelines;
    std::jthread worker;
};
