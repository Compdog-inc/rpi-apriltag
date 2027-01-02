#pragma once

#include <array>
#include <chrono>
#include <mutex>
#include <nlohmann/json.hpp>

namespace pipeline_profiling {
    enum Stage { Capture, Detection, Pose, Stream, Server, Replay, Other, WebSocket, Grab, Count };

    struct Frame {
        std::array<double, Count> stages{};
        double total = 0.0;
    };

    inline double milliseconds(std::chrono::steady_clock::time_point start,
                               std::chrono::steady_clock::time_point end) {
        return std::chrono::duration<double, std::milli>(end - start).count();
    }

    class Aggregate {
    public:
        static nlohmann::json empty() {
            return {{"capture", 0.0}, {"detection", 0.0}, {"pose", 0.0},  {"stream", 0.0},
                    {"server", 0.0},  {"replay", 0.0},    {"other", 0.0}, {"websocket", 0.0},
                    {"grab", 0.0},    {"total", 0.0},     {"frames", 0}};
        }

        void add(const Frame& frame) {
            std::lock_guard lock(mutex);
            for (size_t i = 0; i < Count; ++i)
                pending.stages[i] += frame.stages[i];
            pending.total += frame.total;
            ++count;
        }

        void addService(Stage stage, double ms) {
            std::lock_guard lock(mutex);
            services[stage] += ms;
        }

        nlohmann::json snapshot(
            std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now()) {
            std::lock_guard lock(mutex);
            if (now - last >= std::chrono::seconds(1)) {
                last = now;
                latest = empty();
                latest["frames"] = count;
                if (count) {
                    const char* names[] = {"capture", "detection", "pose",      "stream", "server",
                                           "replay",  "other",     "websocket", "grab"};
                    for (size_t i = 0; i < Count; ++i)
                        latest[names[i]] = pending.stages[i] / count;
                    latest["server"] = services[Server] / count;
                    latest["websocket"] = services[WebSocket] / count;
                    latest["total"] = pending.total / count + latest["server"].get<double>() +
                                      latest["websocket"].get<double>();
                }
                pending = {};
                services = {};
                count = 0;
            }
            return latest;
        }

    private:
        std::mutex mutex;
        std::chrono::steady_clock::time_point last = std::chrono::steady_clock::now();
        Frame pending;
        std::array<double, Count> services{};
        size_t count = 0;
        nlohmann::json latest = empty();
    };
}  // namespace pipeline_profiling
