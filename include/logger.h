#pragma once

#include <memory>
#include <filesystem>
#include <string>

#include <spdlog/spdlog.h>

namespace Logger
{
    void init();

    std::shared_ptr<spdlog::logger> get(const std::string &name);
    std::filesystem::path logFilePath();
}