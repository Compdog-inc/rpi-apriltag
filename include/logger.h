#pragma once

#include <spdlog/spdlog.h>

#include <filesystem>
#include <memory>
#include <string>

namespace Logger {
    void init();

    std::shared_ptr<spdlog::logger> get(const std::string& name);
    std::filesystem::path logFilePath();
}  // namespace Logger