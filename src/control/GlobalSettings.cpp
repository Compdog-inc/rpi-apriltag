#include "control/GlobalSettings.h"
#include "logger.h"

#include <fstream>
#include <mutex>
#include <stdexcept>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

GlobalSettings::GlobalSettings(std::filesystem::path path) : path(std::move(path))
{
    if (!std::filesystem::exists(this->path))
        return;
    try
    {
        std::ifstream file(this->path);
        const auto value = nlohmann::json::parse(file);
        if (!value.is_object() || (value.contains("keepRadioEnabled") && !value.at("keepRadioEnabled").is_boolean()))
            throw std::invalid_argument("Invalid global settings");
        if (value.contains("keepRadioEnabled"))
            keepRadio = value.at("keepRadioEnabled").get<bool>();
    }
    catch (const std::exception &error)
    {
        Logger::get("GlobalSettings")->error("Unable to load global settings: {}", error.what());
    }
}

nlohmann::json GlobalSettings::json() const { return {{"keepRadioEnabled", keepRadioEnabled()}}; }

void GlobalSettings::import(const nlohmann::json &value)
{
    if (!value.is_object())
        throw std::invalid_argument("Global settings must be an object");
    if (value.contains("keepRadioEnabled"))
    {
        if (!value.at("keepRadioEnabled").is_boolean())
            throw std::invalid_argument("keepRadioEnabled must be a boolean");
        setKeepRadioEnabled(value.at("keepRadioEnabled").get<bool>());
    }
}

void GlobalSettings::setKeepRadioEnabled(bool value)
{
    std::lock_guard lock(settingsMutex);
    save(value);
    keepRadio = value;
}

void GlobalSettings::reset()
{
    std::lock_guard lock(settingsMutex);
    std::error_code error;
    std::filesystem::remove(path, error);
    if (error)
        throw std::runtime_error("Unable to remove global settings: " + error.message());
    keepRadio = true;
}

void GlobalSettings::save(bool value)
{
    std::filesystem::create_directories(path.parent_path());
    const auto temporary = std::filesystem::path(path.string() + ".tmp");
    {
        std::ofstream file(temporary, std::ios::trunc);
        if (!file || !(file << nlohmann::json{{"keepRadioEnabled", value}}.dump(2)))
            throw std::runtime_error("Unable to save global settings");
        file.flush();
        if (!file)
            throw std::runtime_error("Unable to flush global settings");
        file.close();
        if (file.fail())
            throw std::runtime_error("Unable to close global settings");
    }
#ifdef _WIN32
    if (!MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING))
        throw std::runtime_error("Unable to replace global settings");
#else
    std::filesystem::rename(temporary, path);
#endif
}
