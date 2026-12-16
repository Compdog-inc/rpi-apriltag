
#pragma once

#include <spdlog/sinks/base_sink.h>
#include <spdlog/details/log_msg.h>

#include <chrono>
#include <cstdio>
#include <ctime>
#include <mutex>
#include <string>

class custom_color_sink final : public spdlog::sinks::base_sink<std::mutex>
{
public:
    custom_color_sink() = default;

protected:
    void sink_it_(const spdlog::details::log_msg &msg) override
    {
        const char *fullColor = "\033[97m";
        const char *mutedColor = "\033[90m";

        switch (msg.level)
        {
        case spdlog::level::trace:
            fullColor = "\033[90m";
            mutedColor = "\033[90m";
            break;

        case spdlog::level::debug:
            fullColor = "\033[94m";
            mutedColor = "\033[34m";
            break;

        case spdlog::level::info:
            fullColor = "\033[97m";
            mutedColor = "\033[90m";
            break;

        case spdlog::level::warn:
            fullColor = "\033[93m";
            mutedColor = "\033[33m";
            break;

        case spdlog::level::err:
            fullColor = "\033[91m";
            mutedColor = "\033[31m";
            break;

        case spdlog::level::critical:
            fullColor = "\033[37;41m";
            mutedColor = "\033[31m";
            break;

        case spdlog::level::off:
        default:
            fullColor = "\033[37m";
            mutedColor = "\033[90m";
            break;
        }

        // Format timestamp.
        const auto time = std::chrono::system_clock::to_time_t(msg.time);

        std::tm tm{};

#ifdef _WIN32
        localtime_s(&tm, &time);
#else
        localtime_r(&time, &tm);
#endif

        char timestamp[32]{};
        std::strftime(
            timestamp,
            sizeof(timestamp),
            "%Y-%m-%d %H:%M:%S",
            &tm);

        const auto milliseconds =
            std::chrono::duration_cast<std::chrono::milliseconds>(
                msg.time.time_since_epoch())
                .count() %
            1000;

        std::string output;
        output.reserve(128 + msg.payload.size() + msg.logger_name.size());

        // [timestamp]
        output += mutedColor;
        output += '[';
        output += timestamp;
        output += '.';

        char ms[4]{};
        std::snprintf(ms, sizeof(ms), "%03lld",
                      static_cast<long long>(milliseconds));

        output += ms;
        output += ']';

        // [level]
        output += ' ';
        output += mutedColor;
        output += '[';
        auto levelString = spdlog::level::to_string_view(msg.level);
        std::string levelStdString(levelString.data(), levelString.size());
        output += levelStdString;
        output += ']';

        // [logger name]
        output += ' ';
        output += mutedColor;
        output += '[';
        output.append(msg.logger_name.data(), msg.logger_name.size());
        output += ']';

        // Message
        output += ' ';
        output += fullColor;
        output.append(msg.payload.data(), msg.payload.size());

        // Reset color
        output += "\033[0m\n";

        std::fwrite(output.data(), 1, output.size(), stdout);
        std::fflush(stdout);
    }

    void flush_() override
    {
        std::fflush(stdout);
    }
};
