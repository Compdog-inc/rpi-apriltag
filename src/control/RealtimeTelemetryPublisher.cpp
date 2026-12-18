#include "control/RealtimeTelemetryPublisher.h"

#include "control/DeviceWebSocket.h"
#include "pipeline/Pipeline.h"

#include <chrono>
#include <vector>

using namespace std::chrono_literals;

RealtimeTelemetryPublisher::RealtimeTelemetryPublisher(DeviceWebSocket &webSocket)
    : webSocket(webSocket), worker([this](std::stop_token stopToken) { run(stopToken); })
{
}

void RealtimeTelemetryPublisher::add(const std::shared_ptr<Pipeline> &pipeline)
{
    std::lock_guard lock(mutex);
    pipelines.insert_or_assign(pipeline->getId(), pipeline);
}

void RealtimeTelemetryPublisher::remove(const std::string &id)
{
    std::lock_guard lock(mutex);
    pipelines.erase(id);
}

void RealtimeTelemetryPublisher::clear()
{
    std::lock_guard lock(mutex);
    pipelines.clear();
}

void RealtimeTelemetryPublisher::stop()
{
    worker.request_stop();
    worker.join();
}

void RealtimeTelemetryPublisher::run(std::stop_token stopToken)
{
    constexpr auto interval = 33'333us;
    auto next = std::chrono::steady_clock::now();
    while (!stopToken.stop_requested())
    {
        std::vector<std::shared_ptr<Pipeline>> current;
        {
            std::lock_guard lock(mutex);
            current.reserve(pipelines.size());
            for (const auto &[id, pipeline] : pipelines)
            {
                (void)id;
                current.push_back(pipeline);
            }
        }
        for (const auto &pipeline : current)
        {
            const std::string &id = pipeline->getId();
            if (webSocket.hasCameraSubscribers(id))
            {
                const auto snapshot = pipeline->snapshot();
                std::lock_guard lock(mutex);
                const auto registered = pipelines.find(id);
                if (registered != pipelines.end() && registered->second == pipeline)
                    webSocket.publishCameraTelemetry(id, snapshot);
            }
        }

        next += interval;
        const auto now = std::chrono::steady_clock::now();
        if (next <= now)
            next = now + interval;
        std::unique_lock lock(mutex);
        wakeup.wait_until(lock, stopToken, next, [] { return false; });
    }
}
