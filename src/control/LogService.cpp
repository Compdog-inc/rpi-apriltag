#include "control/LogService.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <stdexcept>

#ifdef _WIN32
#include <winsock2.h>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/stat.h>
#endif

#include "control/DeviceWebSocket.h"

namespace {
    constexpr size_t pageSize = 100;
    constexpr size_t chunkSize = 4096;

    uint64_t countLines(std::ifstream& file, uint64_t end) {
        std::array<char, chunkSize> buffer;
        uint64_t count = 0, offset = 0;
        bool trailing = false;
        file.clear();
        file.seekg(0);
        while (offset < end) {
            const auto size =
                static_cast<std::streamsize>(std::min<uint64_t>(buffer.size(), end - offset));
            file.read(buffer.data(), size);
            if (file.gcount() != size) throw std::runtime_error("Unable to read log file");
            count += std::count(buffer.begin(), buffer.begin() + size, '\n');
            trailing = buffer[size - 1] != '\n';
            offset += size;
        }
        return count + (trailing ? 1 : 0);
    }

    uint64_t completeEnd(std::ifstream& file, uint64_t end) {
        if (!file || end == 0) return end;
        std::array<char, chunkSize> buffer;
        auto cursor = end;
        while (cursor) {
            const auto start = cursor > buffer.size() ? cursor - buffer.size() : 0;
            const auto amount = static_cast<std::streamsize>(cursor - start);
            file.clear();
            file.seekg(static_cast<std::streamoff>(start));
            file.read(buffer.data(), amount);
            if (file.gcount() != amount) throw std::runtime_error("Unable to read log file");
            for (auto index = amount; index > 0; --index)
                if (buffer[index - 1] == '\n') return start + index;
            cursor = start;
        }
        return 0;
    }
}  // namespace

LogService::LogService(std::filesystem::path path) : path(std::move(path)) {}

std::string LogService::generation() const {
    if (!std::filesystem::exists(path)) return {};
#ifdef _WIN32
    const HANDLE file =
        CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                    nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return {};
    BY_HANDLE_FILE_INFORMATION info{};
    const bool ok = GetFileInformationByHandle(file, &info);
    CloseHandle(file);
    if (!ok) return {};
    return std::to_string(info.dwVolumeSerialNumber) + ":" + std::to_string(info.nFileIndexHigh) +
           ":" + std::to_string(info.nFileIndexLow);
#else
    struct stat info{};
    if (stat(path.c_str(), &info) != 0) return {};
    return std::to_string(info.st_dev) + ":" + std::to_string(info.st_ino);
#endif
}

uint64_t LogService::size() const {
    std::error_code error;
    const auto value = std::filesystem::file_size(path, error);
    return error ? 0 : value;
}

nlohmann::json LogService::page(const nlohmann::json& request) const {
    const auto id = generation();
    const auto messageId = request.at("id");
    const auto length = size();
    std::ifstream file(path, std::ios::binary);
    if (!file && length != 0) throw std::runtime_error("Unable to open log file");
    const auto end =
        request.contains("end") ? request.at("end").get<uint64_t>() : completeEnd(file, length);
    const auto requested = request.contains("cursor") ? request.at("cursor").get<uint64_t>() : end;
    if (request.contains("generation") && request.at("generation") != id)
        return {
            {"type", ServerMessageType::LOG_PAGE},
            {"id", messageId},
            {"generation", id},
            {"reset", true},
            {"lines", nlohmann::json::array()},
            {"cursor", length},
            {"end", length},
            {"hasMore", false},
            {"totalPages", 0},
        };
    if (end > length || requested > end) throw std::invalid_argument("Invalid log cursor");
    if (cachedGeneration != id) {
        cachedGeneration = id;
        totals.clear();
    }
    uint64_t total = 0;
    if (file) {
        auto& cached = totals[end];
        if (!cached) cached = countLines(file, end);
        total = cached;
    }
    std::vector<std::string> lines;
    std::string partial;
    uint64_t cursor = requested;
    bool boundary = true;
    std::array<char, chunkSize> buffer;
    if (cursor && file) {
        while (cursor && lines.size() < pageSize) {
            const auto start = cursor > buffer.size() ? cursor - buffer.size() : 0;
            const auto amount = static_cast<std::streamsize>(cursor - start);
            file.clear();
            file.seekg(static_cast<std::streamoff>(start));
            file.read(buffer.data(), amount);
            if (file.gcount() != amount) throw std::runtime_error("Unable to read log file");
            cursor = start;
            for (auto index = amount; index > 0; --index) {
                const char ch = buffer[index - 1];
                if (ch == '\n') {
                    if (!boundary) {
                        std::reverse(partial.begin(), partial.end());
                        if (!partial.empty() && partial.back() == '\r') partial.pop_back();
                        lines.push_back(std::move(partial));
                        partial.clear();
                    }
                    boundary = false;
                    if (lines.size() == pageSize) {
                        cursor = start + index;
                        break;
                    }
                } else {
                    boundary = false;
                    partial.push_back(ch);
                }
            }
        }
        if ((!partial.empty() || !boundary) && lines.size() < pageSize && cursor == 0) {
            std::reverse(partial.begin(), partial.end());
            if (!partial.empty() && partial.back() == '\r') partial.pop_back();
            lines.push_back(std::move(partial));
        }
    }
    std::reverse(lines.begin(), lines.end());
    return {
        {"type", ServerMessageType::LOG_PAGE},
        {"id", messageId},
        {"generation", id},
        {"reset", false},
        {"lines", lines},
        {"cursor", cursor},
        {"end", end},
        {"hasMore", cursor > 0},
        {"totalPages", (total + pageSize - 1) / pageSize},
    };
}

nlohmann::json LogService::live(const std::string& previous, uint64_t cursor) const {
    const auto id = generation();
    const auto length = size();
    if (id != previous || cursor > length)
        return {{"type", ServerMessageType::LOG_LIVE},
                {"generation", id},
                {"cursor", length},
                {"lines", nlohmann::json::array()},
                {"reset", true}};
    std::ifstream file(path, std::ios::binary);
    if (!file && length != 0) throw std::runtime_error("Unable to open log file");
    std::vector<std::string> lines;
    if (file && cursor < length) {
        file.seekg(static_cast<std::streamoff>(cursor));
        std::string line;
        uint64_t position = cursor;
        while (lines.size() < pageSize && position < length && std::getline(file, line)) {
            const auto next = file.tellg();
            if (file.eof() || next == std::streampos(-1) || static_cast<uint64_t>(next) > length)
                break;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            lines.push_back(std::move(line));
            position = static_cast<uint64_t>(next);
        }
        cursor = position;
    }
    return {
        {"type", ServerMessageType::LOG_LIVE},
        {"generation", id},
        {"cursor", cursor},
        {"lines", lines},
        {"reset", false},
    };
}
