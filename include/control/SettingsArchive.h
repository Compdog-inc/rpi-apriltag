#pragma once

#include <nlohmann/json.hpp>
#include <vector>

namespace settings_archive {
    std::vector<uint8_t> pack(const nlohmann::json& files);
    nlohmann::json unpack(const std::vector<uint8_t>& archive);
}  // namespace settings_archive
