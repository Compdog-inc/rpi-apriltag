#include "logger.h"

#include <mutex>
#include <vector>
#include <chrono>

#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/sinks/rotating_file_sink.h>

#include "device/utils.h"

#include "logger/custom_color_sink.hpp"

namespace spdlog
{
    SPDLOG_API std::shared_ptr<logger> get(const std::string &name);
    SPDLOG_API void register_logger(std::shared_ptr<logger> logger);
}

static std::shared_ptr<spdlog::logger> _internal_get(const std::string &name, const std::vector<spdlog::sink_ptr> &sinks)
{
    if (auto existing = spdlog::get(name))
        return existing;

    auto logger = std::make_shared<spdlog::logger>(
        name,
        sinks.begin(),
        sinks.end());

    logger->set_level(spdlog::level::trace);
    logger->flush_on(spdlog::level::trace);

    spdlog::register_logger(logger);

    return logger;
}

namespace Logger
{
    std::filesystem::path logFilePath()
    {
        return executable_directory().parent_path() / "logs" / "goatvision.log";
    }
    static std::mutex loggerMutex;

    static std::vector<spdlog::sink_ptr> sinks;

    static bool initialized = false;

    void init()
    {
        std::lock_guard<std::mutex> lock(loggerMutex);

        if (initialized)
            return;

        static constexpr size_t file_size{5ull * 1024ull * 1024ull};
        static constexpr size_t rotating_files{5u};
        const std::filesystem::path filename = logFilePath();

        sinks.clear();

        std::vector<spdlog::spdlog_ex> exceptions;

        auto consoleSink =
            std::make_shared<custom_color_sink>();
        sinks.push_back(consoleSink);

        try
        {
            auto fileSink = std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
                filename.string(), file_size, rotating_files, true);
            fileSink->set_pattern(
                "[%Y-%m-%d %H:%M:%S.%e] [%l] [%n] %v");

            sinks.push_back(fileSink);
        }
        catch (const spdlog::spdlog_ex &ex)
        {
            exceptions.push_back(ex);
        }

        using namespace std::chrono_literals;
        spdlog::flush_every(1s);

        auto logger = _internal_get("Logger", sinks);

        for (const auto &exc : exceptions)
        {
            logger->error("Failed to create log file sink: {}", exc.what());
        }

        initialized = true;
    }

    std::shared_ptr<spdlog::logger> get(const std::string &name)
    {
        std::lock_guard<std::mutex> lock(loggerMutex);

        if (!initialized)
            throw std::runtime_error("Logger not initialized!");

        auto logger = _internal_get(name, sinks);

        return logger;
    }
}