#pragma once

#include <atomic>
#include <filesystem>
#include <mutex>
#include <nlohmann/json.hpp>
#include <string>

#include "apriltag/FieldLayoutNames.h"
#include "control/SettingsPersistence.h"

class GlobalSettings {
public:
    explicit GlobalSettings(std::filesystem::path path);
    bool keepRadioEnabled() const {
        return keepRadio.load();
    }
    std::string robotSerialPort() const;
    std::string fieldLayout() const;
    size_t replayMemoryLimit() const;
    void setKeepRadioEnabled(bool value);
    void setRobotSerialPort(const std::string& value);
    void setFieldLayout(const std::string& value);
    void setReplayMemoryLimit(size_t value);
    void reset();
    nlohmann::json json() const;
    void import(const nlohmann::json& value);
    void flush();
    void flushIfDue();

private:
    void save();
    std::filesystem::path path;
    mutable std::mutex settingsMutex;
    std::atomic_bool keepRadio{true};
    std::string robotPort;
    std::string fieldLayoutName = field_layout::field2027Override;
    size_t replayMemoryMb = 512;
    SettingsPersistence persistence;
};
