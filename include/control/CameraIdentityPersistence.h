#pragma once

#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <utility>

inline nlohmann::json cameraIdentityToJson(nlohmann::json device, const std::string& physicalId,
                                           const std::string& displayName = "") {
    nlohmann::json identity = {{"device", std::move(device)}, {"physicalId", physicalId}};
    if (!displayName.empty()) identity["displayName"] = displayName;
    return identity;
}

inline std::string cameraPhysicalIdFromJson(const nlohmann::json& camera,
                                            const std::string& logicalId) {
    return camera.value("physicalId", logicalId);
}

inline std::string cameraDisplayNameFromJson(const nlohmann::json& value) {
    if (!value.is_string()) throw std::invalid_argument("Camera name must be a string");
    const std::string name = value.get<std::string>();
    bool hasVisibleCharacter = false;
    for (unsigned char character : name) {
        if (character < 0x20 || character == 0x7f)
            throw std::invalid_argument("Camera name cannot contain control characters");
        if (character != ' ') hasVisibleCharacter = true;
    }
    if (!hasVisibleCharacter || name.size() > 256)
        throw std::invalid_argument("Camera name must contain 1 to 256 bytes");
    return name;
}

inline std::string savedCameraDisplayName(const nlohmann::json& camera) {
    return camera.contains("displayName") ? cameraDisplayNameFromJson(camera.at("displayName"))
                                          : std::string{};
}
