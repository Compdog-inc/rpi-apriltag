#pragma once

#include <string>
#include <utility>

#include <nlohmann/json.hpp>

inline nlohmann::json cameraIdentityToJson(nlohmann::json device, const std::string &physicalId)
{
    return {{"device", std::move(device)}, {"physicalId", physicalId}};
}

inline std::string cameraPhysicalIdFromJson(const nlohmann::json &camera, const std::string &logicalId)
{
    return camera.value("physicalId", logicalId);
}
