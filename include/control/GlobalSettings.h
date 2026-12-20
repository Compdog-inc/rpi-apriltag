#pragma once

#include <atomic>
#include <filesystem>
#include <mutex>
#include <nlohmann/json.hpp>

class GlobalSettings
{
public:
    explicit GlobalSettings(std::filesystem::path path);
    bool keepRadioEnabled() const { return keepRadio.load(); }
    void setKeepRadioEnabled(bool value);
    void reset();
    nlohmann::json json() const;
    void import(const nlohmann::json &value);

private:
    void save(bool value);
    std::filesystem::path path;
    std::mutex settingsMutex;
    std::atomic_bool keepRadio{true};
};
