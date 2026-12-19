#include "control/RobotLink.h"

#include "pipeline/PoseMath.h"
#include "pipeline/RobotPoseTracker.h"

#include "logger.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <stdexcept>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace
{
    using namespace std::chrono_literals;
    constexpr size_t maxPayload = 1024;
    constexpr size_t maxOutput = 8192;

    int64_t micros(RobotLink::Clock::time_point time)
    {
        return std::chrono::duration_cast<std::chrono::microseconds>(time.time_since_epoch()).count();
    }

    uint32_t crc32(const uint8_t *data, size_t size)
    {
        uint32_t crc = 0xffffffffu;
        for (size_t i = 0; i < size; ++i)
        {
            crc ^= data[i];
            for (int bit = 0; bit < 8; ++bit)
                crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
        }
        return ~crc;
    }

    bool integer(const nlohmann::json &value)
    {
        return value.is_number_integer() && (!value.is_number_unsigned() ||
                                             value.get<uint64_t>() <= static_cast<uint64_t>(std::numeric_limits<int64_t>::max()));
    }
}

RobotLink::RobotLink(std::filesystem::path path)
    : settingsPath(std::move(path)), logger(Logger::get("RobotLink")), serial(makeSerialPort())
{
    if (!std::filesystem::exists(settingsPath))
    {
        logger->warn("Robot serial settings file does not exist: {}", settingsPath.string());
        return;
    }
    try
    {
        logger->debug("Loading robot serial settings from: {}", settingsPath.string());
        std::ifstream file(settingsPath);
        const auto settings = nlohmann::json::parse(file);
        const auto saved = settings.at("port").get<std::string>();
        if (!validSerialPort(saved))
            throw std::invalid_argument("Saved serial port is invalid for this platform");
        port = saved;
    }
    catch (const std::exception &error)
    {
        logger->error("Unable to load robot serial settings: {}", error.what());
    }
}

RobotLink::~RobotLink() = default;

void RobotLink::setPort(const std::string &next, RobotPoseTracker &tracker)
{
    if (!validSerialPort(next))
#ifdef _WIN32
        throw std::invalid_argument("Serial port must be empty or a COM port such as COM3");
#else
        throw std::invalid_argument("Serial port must be empty or a /dev/ path");
#endif
    std::filesystem::create_directories(settingsPath.parent_path());
    const auto temporary = std::filesystem::path(settingsPath.string() + ".tmp");
    {
        std::ofstream file(temporary, std::ios::trunc);
        if (!file || !(file << nlohmann::json{{"port", next}}.dump(2)) || !file.flush())
            throw std::runtime_error("Unable to save robot serial settings");
    }
#ifdef _WIN32
    if (!MoveFileExW(temporary.c_str(), settingsPath.c_str(), MOVEFILE_REPLACE_EXISTING))
        throw std::runtime_error("Unable to replace robot serial settings: " + std::to_string(GetLastError()));
#else
    std::filesystem::rename(temporary, settingsPath);
#endif
    disconnect(tracker);
    port = next;
    nextOpen = {};
}

void RobotLink::disconnect(RobotPoseTracker &tracker)
{
    serial->close();
    input.clear();
    output.clear();
    robotOffsetMicros.reset();
    lastSync = {};
    lastRobotPose = {};
    externalMode = 0;
    tracker.clearRobotPose();
}

void RobotLink::reset(RobotPoseTracker &tracker)
{
    disconnect(tracker);
    port.clear();
    nextOpen = {};
    std::error_code error;
    std::filesystem::remove(settingsPath, error);
    if (error)
        throw std::runtime_error("Unable to remove robot serial settings: " + error.message());
}

bool RobotLink::queue(const nlohmann::json &message)
{
    const auto payload = nlohmann::json::to_msgpack(message);
    if (payload.size() > maxPayload || output.size() + payload.size() + 8 > maxOutput)
        return false;
    output.push_back(0x47);
    output.push_back(0x56);
    output.push_back(static_cast<uint8_t>(payload.size() >> 8));
    output.push_back(static_cast<uint8_t>(payload.size()));
    output.insert(output.end(), payload.begin(), payload.end());
    const uint32_t crc = crc32(payload.data(), payload.size());
    for (int shift = 24; shift >= 0; shift -= 8)
        output.push_back(static_cast<uint8_t>(crc >> shift));
    return true;
}

nlohmann::json RobotLink::visionMessage(const RobotPoseMeasurement &measurement,
                                        int64_t robotTimestamp)
{
    const auto pose = pose_math::components(measurement.estimate.pose);
    return nlohmann::json::array({2, robotTimestamp, pose[0], pose[1], pose[5],
                                  measurement.estimate.averageTagDistance.value()});
}

void RobotLink::warnInvalid(const char *reason, Clock::time_point now)
{
    if (lastInvalidWarning == Clock::time_point{} || now - lastInvalidWarning >= 5s)
    {
        logger->warn("Rejected robot serial message: {}", reason);
        lastInvalidWarning = now;
    }
}

void RobotLink::processMessage(const nlohmann::json &message, RobotPoseTracker &tracker,
                               Clock::time_point now)
{
    if (!message.is_array() || message.empty() || !integer(message[0]))
    {
        warnInvalid("expected a message array and numeric type", now);
        return;
    }
    const int64_t type = message[0].get<int64_t>();
    if (type == 1 && message.size() == 5 && integer(message[1]) &&
        integer(message[2]) && integer(message[3]) && integer(message[4]))
    {
        const int64_t sequence = message[1].get<int64_t>();
        const int64_t sent = message[2].get<int64_t>();
        const int64_t received = message[3].get<int64_t>();
        const int64_t replied = message[4].get<int64_t>();
        const int64_t nowUs = micros(now);
        if (sequence < 0 || static_cast<uint64_t>(sequence) != syncSequence ||
            sent != syncSent || received < 0 || replied < received || nowUs < sent)
        {
            warnInvalid("invalid sync response", now);
            return;
        }
        const double rtt = static_cast<double>(nowUs - sent) -
                           static_cast<double>(replied - received);
        if (rtt < 0 || rtt > 200000)
        {
            warnInvalid("sync round trip outside accepted range", now);
            return;
        }
        const double offset = (static_cast<double>(received) - sent +
                               static_cast<double>(replied) - nowUs) /
                              2.0;
        if (robotOffsetMicros && std::abs(offset - *robotOffsetMicros) > 500000)
        {
            tracker.clearRobotPose();
            externalMode = 0;
            lastRobotPose = {};
        }
        robotOffsetMicros = offset;
        lastSync = now;
    }
    else if (type == 4 && message.size() == 2 && integer(message[1]) &&
             robotOffsetMicros && now - lastSync <= 3s)
    {
        const int64_t nextMode = message[1].get<int64_t>();
        if (nextMode < 0 || nextMode > 2)
        {
            warnInvalid("unknown external pose mode", now);
            return;
        }
        externalMode = static_cast<int>(nextMode);
        tracker.setRobotMode(static_cast<RobotPoseTracker::ExternalMode>(externalMode));
        if (externalMode == 0)
            lastRobotPose = {};
    }
    else if (type == 3 && message.size() == 8 && integer(message[1]) &&
             message[2].is_number() && message[3].is_number() && message[4].is_number() &&
             message[5].is_number() && message[6].is_number() && message[7].is_number() &&
             robotOffsetMicros && now - lastSync <= 3s)
    {
        const double x = message[2].get<double>();
        const double y = message[3].get<double>();
        const double yaw = message[4].get<double>();
        const double forward = message[5].get<double>();
        const double left = message[6].get<double>();
        const double angular = message[7].get<double>();
        const int64_t robotTimestamp = message[1].get<int64_t>();
        const double time = static_cast<double>(robotTimestamp) - *robotOffsetMicros;
        const double current = static_cast<double>(micros(now));
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(yaw) ||
            !std::isfinite(forward) || !std::isfinite(left) || !std::isfinite(angular) ||
            std::abs(x) > 1000 || std::abs(y) > 1000 || std::abs(yaw) > 1000 ||
            std::abs(forward) > 100 || std::abs(left) > 100 || std::abs(angular) > 100 ||
            robotTimestamp < 0 || time < current - 250000 || time > current + 50000)
        {
            warnInvalid("invalid or stale robot pose", now);
            return;
        }
        const auto stamp = Clock::time_point(std::chrono::microseconds(static_cast<int64_t>(time)));
        if (tracker.setRobotPose(stamp, Pose2d(units::length::meter_t(x), units::length::meter_t(y), units::angle::radian_t(yaw)),
                                 forward, left, angular))
            lastRobotPose = stamp;
    }
    else
        warnInvalid("unexpected message type, fields, or unsynchronized clock", now);
}

void RobotLink::processInput(RobotPoseTracker &tracker, Clock::time_point now)
{
    while (input.size() >= 4)
    {
        if (input[0] != 0x47 || input[1] != 0x56)
        {
            input.erase(input.begin());
            continue;
        }
        const size_t size = (static_cast<size_t>(input[2]) << 8) | input[3];
        if (size == 0 || size > maxPayload)
        {
            warnInvalid("invalid frame length", now);
            input.erase(input.begin());
            continue;
        }
        if (input.size() < size + 8)
            break;
        uint32_t expected = 0;
        for (size_t i = size + 4; i < size + 8; ++i)
            expected = (expected << 8) | input[i];
        if (expected == crc32(input.data() + 4, size))
        {
            try
            {
                const auto message = nlohmann::json::from_msgpack(input.begin() + 4, input.begin() + 4 + size);
                processMessage(message, tracker, now);
            }
            catch (const nlohmann::json::exception &error)
            {
                logger->warn("Invalid robot serial message: {}", error.what());
            }
            input.erase(input.begin(), input.begin() + size + 8);
        }
        else
        {
            warnInvalid("frame checksum mismatch", now);
            input.erase(input.begin());
        }
    }
}

void RobotLink::tick(RobotPoseTracker &tracker)
{
    const auto now = Clock::now();
    if (!serial->isOpen())
    {
        if (port.empty() || now < nextOpen)
            return;
        nextOpen = now + 1s;
        if (!serial->open(port))
        {
            logger->warn("Unable to open robot serial port '{}': {}", port, serial->error());
            return;
        }
        nextSync = now;
    }
    uint8_t buffer[512];
    for (int reads = 0; reads < 16; ++reads)
    {
        const auto result = serial->read(buffer, sizeof(buffer));
        if (result.status == SerialIoResult::Status::Ready)
        {
            input.insert(input.end(), buffer, buffer + result.bytes);
            processInput(tracker, Clock::now());
        }
        else if (result.status == SerialIoResult::Status::Error)
        {
            logger->warn("Robot serial port disconnected: {}", serial->error());
            disconnect(tracker);
            return;
        }
        else
            break;
    }
    if (robotOffsetMicros && now - lastSync > 3s)
    {
        robotOffsetMicros.reset();
        tracker.clearRobotPose();
        externalMode = 0;
        lastRobotPose = {};
    }
    if (now >= nextSync)
    {
        nextSync = now + 1s;
        syncSent = micros(now);
        ++syncSequence;
        if (!queue(nlohmann::json::array({0, syncSequence, syncSent})))
        {
            logger->warn("Robot serial output is congested");
            disconnect(tracker);
            return;
        }
    }
    if (robotOffsetMicros)
    {
        if (auto measurement = tracker.takeMeasurement(now))
        {
            const double robotTime = micros(measurement->captureTime) + *robotOffsetMicros;
            if (robotTime >= 0 && robotTime < 9e18 &&
                !queue(visionMessage(*measurement, static_cast<int64_t>(std::llround(robotTime)))))
            {
                logger->warn("Robot serial output is congested");
                disconnect(tracker);
                return;
            }
        }
    }
    if (!output.empty())
    {
        const auto result = serial->write(output.data(), output.size());
        if (result.bytes > 0)
            output.erase(output.begin(), output.begin() + result.bytes);
        if (result.status == SerialIoResult::Status::WouldBlock)
            return;
        if (result.status == SerialIoResult::Status::Error)
        {
            logger->warn("Unable to write robot serial port: {}", serial->error());
            disconnect(tracker);
            return;
        }
    }
}

nlohmann::json RobotLink::snapshot() const
{
    const auto now = Clock::now();
    const bool connected = serial->isOpen() && robotOffsetMicros && now - lastSync <= 3s;
    return {
        {"port", port},
        {"connected", connected},
        {"poseRecent", connected && lastRobotPose != Clock::time_point{} && now - lastRobotPose <= 250ms},
        {"externalPoseMode", externalMode == 2 ? "EXTERNAL_ONLY" : externalMode == 1 ? "FILTERED"
                                                                                     : "INTERNAL_ONLY"},
        {"timeSeconds", connected ? nlohmann::json((micros(now) + *robotOffsetMicros) / 1e6)
                                  : nlohmann::json(nullptr)},
    };
}
