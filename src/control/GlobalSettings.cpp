#include "control/GlobalSettings.h"

#include <fstream>
#include <mutex>
#include <stdexcept>

#include "apriltag/FieldLayoutNames.h"
#include "control/SerialPort.h"
#include "logger.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

GlobalSettings::GlobalSettings(std::filesystem::path path) : path(std::move(path)) {
    if (!std::filesystem::exists(this->path)) return;
    try {
        std::ifstream file(this->path);
        const auto value = nlohmann::json::parse(file);
        if (!value.is_object() ||
            (value.contains("keepRadioEnabled") && !value.at("keepRadioEnabled").is_boolean()))
            throw std::invalid_argument("Invalid global settings");
        if (value.contains("keepRadioEnabled"))
            keepRadio = value.at("keepRadioEnabled").get<bool>();
        if (value.contains("robotSerialPort")) {
            if (!value.at("robotSerialPort").is_string())
                throw std::invalid_argument("Invalid robot serial port");
            robotPort = value.at("robotSerialPort").get<std::string>();
        }
        if (value.contains("fieldLayout")) {
            if (!value.at("fieldLayout").is_string())
                throw std::invalid_argument("Invalid field layout");
            const auto name = value.at("fieldLayout").get<std::string>();
            if (name != field_layout::field2027Override)
                throw std::invalid_argument("Unknown field layout");
            fieldLayoutName = name;
        }
        if (value.contains("replayMemoryLimit")) {
            const auto& limit = value.at("replayMemoryLimit");
            if (!limit.is_number_integer() ||
                (limit.is_number_unsigned() ? limit.get<uint64_t>() < 1 || limit.get<uint64_t>() > 16384
                                            : limit.get<int64_t>() < 1 || limit.get<int64_t>() > 16384))
                throw std::invalid_argument("Invalid replay memory limit");
            replayMemoryMb = limit.get<size_t>();
        }
    } catch (const std::exception& error) {
        Logger::get("GlobalSettings")->error("Unable to load global settings: {}", error.what());
    }
}

nlohmann::json GlobalSettings::json() const {
    return {{"keepRadioEnabled", keepRadioEnabled()},
            {"robotSerialPort", robotSerialPort()},
            {"fieldLayout", fieldLayout()},
            {"replayMemoryLimit", replayMemoryLimit()}};
}

size_t GlobalSettings::replayMemoryLimit() const {
    std::lock_guard lock(settingsMutex);
    return replayMemoryMb;
}

std::string GlobalSettings::fieldLayout() const {
    std::lock_guard lock(settingsMutex);
    return fieldLayoutName;
}

std::string GlobalSettings::robotSerialPort() const {
    std::lock_guard lock(settingsMutex);
    return robotPort;
}

void GlobalSettings::import(const nlohmann::json& value) {
    if (!value.is_object()) throw std::invalid_argument("Global settings must be an object");
    if (value.contains("keepRadioEnabled")) {
        if (!value.at("keepRadioEnabled").is_boolean())
            throw std::invalid_argument("keepRadioEnabled must be a boolean");
        setKeepRadioEnabled(value.at("keepRadioEnabled").get<bool>());
    }
    if (value.contains("robotSerialPort")) {
        if (!value.at("robotSerialPort").is_string())
            throw std::invalid_argument("robotSerialPort must be a string");
        const auto port = value.at("robotSerialPort").get<std::string>();
        setRobotSerialPort(port);
    }
    if (value.contains("fieldLayout")) {
        if (!value.at("fieldLayout").is_string())
            throw std::invalid_argument("fieldLayout must be a string");
        setFieldLayout(value.at("fieldLayout").get<std::string>());
    }
    if (value.contains("replayMemoryLimit")) {
        const auto& limit = value.at("replayMemoryLimit");
        if (!limit.is_number_integer() ||
            (limit.is_number_unsigned() ? limit.get<uint64_t>() < 1 || limit.get<uint64_t>() > 16384
                                        : limit.get<int64_t>() < 1 || limit.get<int64_t>() > 16384))
            throw std::invalid_argument("Replay memory limit must be between 1 and 16384 MB");
        setReplayMemoryLimit(limit.get<size_t>());
    }
}

void GlobalSettings::setReplayMemoryLimit(size_t value) {
    if (value < 1 || value > 16384)
        throw std::invalid_argument("Replay memory limit must be between 1 and 16384 MB");
    std::lock_guard lock(settingsMutex);
    if (replayMemoryMb == value) return;
    replayMemoryMb = value;
    persistence.mark();
}

void GlobalSettings::setFieldLayout(const std::string& value) {
    if (value != field_layout::field2027Override)
        throw std::invalid_argument("Unknown field layout");
    std::lock_guard lock(settingsMutex);
    if (fieldLayoutName == value) return;
    fieldLayoutName = value;
    persistence.mark();
}

void GlobalSettings::setKeepRadioEnabled(bool value) {
    std::lock_guard lock(settingsMutex);
    if (keepRadio == value) return;
    keepRadio = value;
    persistence.mark();
}

void GlobalSettings::setRobotSerialPort(const std::string& value) {
    if (!validSerialPort(value)) throw std::invalid_argument("Invalid robot serial port");
    std::lock_guard lock(settingsMutex);
    if (robotPort == value) return;
    robotPort = value;
    persistence.mark();
}

void GlobalSettings::reset() {
    std::lock_guard lock(settingsMutex);
    std::error_code error;
    std::filesystem::remove(path, error);
    if (error) throw std::runtime_error("Unable to remove global settings: " + error.message());
    keepRadio = true;
    robotPort.clear();
    fieldLayoutName = field_layout::field2027Override;
    replayMemoryMb = 512;
    persistence.clear();
}

void GlobalSettings::flush() {
    std::lock_guard lock(settingsMutex);
    if (!persistence.pending()) return;
    save();
    persistence.clear();
}

void GlobalSettings::flushIfDue() {
    bool due;
    {
        std::lock_guard lock(settingsMutex);
        due = persistence.due();
    }
    if (due) {
        try {
            flush();
        } catch (const std::exception& error) {
            Logger::get("GlobalSettings")->error("{}", error.what());
        }
    }
}

void GlobalSettings::save() {
    std::filesystem::create_directories(path.parent_path());
    const auto temporary = std::filesystem::path(path.string() + ".tmp");
    {
        std::ofstream file(temporary, std::ios::trunc);
        if (!file || !(file << nlohmann::json{{"keepRadioEnabled", keepRadio.load()},
                                              {"robotSerialPort", robotPort},
                                              {"fieldLayout", fieldLayoutName},
                                              {"replayMemoryLimit", replayMemoryMb}}
                                   .dump(2)))
            throw std::runtime_error("Unable to save global settings");
        file.flush();
        if (!file) throw std::runtime_error("Unable to flush global settings");
        file.close();
        if (file.fail()) throw std::runtime_error("Unable to close global settings");
    }
#ifdef _WIN32
    if (!MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING))
        throw std::runtime_error("Unable to replace global settings");
#else
    std::filesystem::rename(temporary, path);
#endif
}
