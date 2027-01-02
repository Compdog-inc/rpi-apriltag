#pragma once

#include <spdlog/spdlog.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

#include "control/GlobalSettings.h"
#include "control/SerialPort.h"

class RobotPoseTracker;
struct RobotPoseMeasurement;

class RobotLink {
public:
    using Clock = std::chrono::steady_clock;
    explicit RobotLink(std::shared_ptr<GlobalSettings> settings = nullptr);
    ~RobotLink();

    void tick(RobotPoseTracker& tracker);
    nlohmann::json snapshot() const;
    void setReplayCallback(std::function<void(double)> callback);

private:
    friend struct RobotLinkTest;
    void disconnect(RobotPoseTracker& tracker);
    void processInput(RobotPoseTracker& tracker, Clock::time_point now);
    void processMessage(const nlohmann::json& message, RobotPoseTracker& tracker,
                        Clock::time_point now);
    bool queue(const nlohmann::json& message);
    static nlohmann::json visionMessage(const RobotPoseMeasurement& measurement,
                                        int64_t robotTimestamp);
    void warnInvalid(const char* reason, Clock::time_point now);

    std::shared_ptr<spdlog::logger> logger;
    std::shared_ptr<GlobalSettings> settings;
    std::string port;
    std::unique_ptr<SerialPort> serial;
    std::vector<uint8_t> input;
    std::vector<uint8_t> output;
    Clock::time_point nextOpen{};
    Clock::time_point nextSync{};
    Clock::time_point lastSync{};
    Clock::time_point lastRobotPose{};
    Clock::time_point lastInvalidWarning{};
    int64_t syncSent = 0;
    uint64_t syncSequence = 0;
    int externalMode = 0;
    std::optional<double> robotOffsetMicros;
    std::function<void(double)> replayCallback;
};
