#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>

#include "control/SerialPort.h"

class RobotPoseTracker;
struct RobotPoseMeasurement;

class RobotLink
{
public:
    using Clock = std::chrono::steady_clock;
    RobotLink(std::filesystem::path settingsPath);
    ~RobotLink();

    void setPort(const std::string &port, RobotPoseTracker &tracker);
    void reset(RobotPoseTracker &tracker);
    void tick(RobotPoseTracker &tracker);
    nlohmann::json snapshot() const;

private:
    friend struct RobotLinkTest;
    void disconnect(RobotPoseTracker &tracker);
    void processInput(RobotPoseTracker &tracker, Clock::time_point now);
    void processMessage(const nlohmann::json &message, RobotPoseTracker &tracker,
                        Clock::time_point now);
    bool queue(const nlohmann::json &message);
    static nlohmann::json visionMessage(const RobotPoseMeasurement &measurement,
                                        int64_t robotTimestamp);
    void warnInvalid(const char *reason, Clock::time_point now);

    std::filesystem::path settingsPath;
    std::shared_ptr<spdlog::logger> logger;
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
};
