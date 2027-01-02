#pragma once

#include <atomic>
#include <filesystem>
#include <mutex>
#include <nlohmann/json.hpp>
#include <string>
#include "control/SettingsPersistence.h"

class GlobalSettings {
public:
    explicit GlobalSettings(std::filesystem::path path);
    bool keepRadioEnabled() const {
        return keepRadio.load();
    }
    std::string robotSerialPort() const;
    void setKeepRadioEnabled(bool value);
    void setRobotSerialPort(const std::string& value);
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
    SettingsPersistence persistence;
};
