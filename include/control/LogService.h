#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>

#include <nlohmann/json.hpp>

class LogService
{
public:
    explicit LogService(std::filesystem::path path);
    nlohmann::json page(const nlohmann::json &request) const;
    nlohmann::json live(const std::string &generation, uint64_t cursor) const;
    std::string generation() const;
    uint64_t size() const;

private:
    std::filesystem::path path;
    mutable std::unordered_map<uint64_t, uint64_t> totals;
    mutable std::string cachedGeneration;
};
