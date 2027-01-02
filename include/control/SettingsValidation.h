#pragma once

#include <cmath>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "control/CameraMatching.h"

inline int readInteger(const nlohmann::json& object, const char* key, int current, int minimum,
                       int maximum) {
    if (!object.contains(key)) return current;
    const auto& item = object.at(key);
    if (!item.is_number_integer())
        throw std::invalid_argument(std::string(key) + " must be an integer");
    const double value = item.get<double>();
    if (value < minimum || value > maximum)
        throw std::invalid_argument(std::string(key) + " is outside the supported range");
    return item.get<int>();
}

inline double readNumber(const nlohmann::json& object, const char* key, double current,
                         double minimum, double maximum) {
    if (!object.contains(key)) return current;
    if (!object.at(key).is_number())
        throw std::invalid_argument(std::string(key) + " must be a number");
    const double value = object.at(key).get<double>();
    if (!std::isfinite(value) || value < minimum || value > maximum)
        throw std::invalid_argument(std::string(key) + " is outside the supported range");
    return value;
}

inline bool readBoolean(const nlohmann::json& object, const char* key, bool current) {
    if (!object.contains(key)) return current;
    if (!object.at(key).is_boolean())
        throw std::invalid_argument(std::string(key) + " must be a boolean");
    return object.at(key).get<bool>();
}

template <typename Detection>
void readDetectionSettings(const nlohmann::json& settings, Detection& next,
                           std::unordered_set<uint8_t>& tagIds) {
    if (!settings.is_object()) throw std::invalid_argument("detection settings must be an object");
    next.decimate = readNumber(settings, "decimate", next.decimate, 1.0, 8.0);
    next.blur = readNumber(settings, "blur", next.blur, 0.0, 5.0);
    next.threads = static_cast<uint8_t>(readInteger(settings, "threads", next.threads, 1, 16));
    next.decisionMargin = readNumber(settings, "decisionMargin", next.decisionMargin, 0.0, 255.0);
    next.refineEdges = readBoolean(settings, "refineEdges", next.refineEdges);
    if constexpr (requires { next.enablePoseEstimation; })
        next.enablePoseEstimation =
            readBoolean(settings, "enablePoseEstimation", next.enablePoseEstimation);
    next.snapRobotPoseToFloor =
        readBoolean(settings, "snapRobotPoseToFloor", next.snapRobotPoseToFloor);
    next.alwaysUseSingleTagPoseEstimation = readBoolean(
        settings, "alwaysUseSingleTagPoseEstimation", next.alwaysUseSingleTagPoseEstimation);
    if (settings.contains("singleTagPoseAlgorithm")) {
        const auto& value = settings.at("singleTagPoseAlgorithm");
        if (value.is_number_integer() && value.get<int>() >= 0 && value.get<int>() <= 4) {
            next.singleTagPoseAlgorithm =
                static_cast<decltype(next.singleTagPoseAlgorithm)>(value.get<int>());
        } else
            throw std::invalid_argument("Unsupported singleTagPoseAlgorithm");
    }
    if (settings.contains("tagFilterIds")) {
        const auto& values = settings.at("tagFilterIds");
        if (!values.is_array() || values.size() > 256)
            throw std::invalid_argument("tagFilterIds must be an array of at most 256 IDs");
        std::unordered_set<uint8_t> parsed;
        for (const auto& id : values) {
            if (!id.is_number_integer() || id.get<double>() < 0 || id.get<double>() > 255)
                throw std::invalid_argument("Tag IDs must be integers between 0 and 255");
            parsed.insert(id.get<uint8_t>());
        }
        tagIds = std::move(parsed);
    }
    if constexpr (requires { next.tagFamily; })
        if (settings.contains("tagFamily")) {
            if (!settings.at("tagFamily").is_string() || settings.at("tagFamily") != "circle21h7")
                throw std::invalid_argument("Unsupported tagFamily");
            next.tagFamily = settings.at("tagFamily").get<std::string>();
        }
}

struct ImportIdentity {
    std::string id;
    std::string name;
    std::string physicalId;
};

inline std::vector<size_t> resolveImportMatches(const std::vector<ImportIdentity>& imports,
                                                const std::vector<ImportIdentity>& inventory,
                                                const std::vector<CameraIdentity>& discovered) {
    std::unordered_map<std::string, size_t> importNames, inventoryNames, discoveredNames;
    std::unordered_set<std::string> importIds;
    for (const auto& entry : imports) {
        if (entry.id.empty() || !importIds.insert(entry.id).second)
            throw std::invalid_argument("Import contains an empty or duplicate camera ID");
        if (!entry.name.empty()) ++importNames[entry.name];
    }
    for (const auto& entry : inventory)
        if (!entry.name.empty()) ++inventoryNames[entry.name];
    for (const auto& entry : discovered)
        if (!entry.name.empty()) ++discoveredNames[entry.name];

    std::vector<size_t> matches(imports.size(), inventory.size());
    std::unordered_set<size_t> used;
    for (size_t i = 0; i < imports.size(); ++i) {
        const auto& entry = imports[i];
        if (!entry.name.empty() && importNames[entry.name] == 1 &&
            inventoryNames[entry.name] == 1 && discoveredNames[entry.name] <= 1)
            for (size_t j = 0; j < inventory.size(); ++j)
                if (inventory[j].name == entry.name) matches[i] = j;
    }
    for (size_t i = 0; i < imports.size(); ++i) {
        if (matches[i] == inventory.size()) {
            std::vector<size_t> candidates;
            for (size_t j = 0; j < inventory.size(); ++j)
                if (imports[i].id == inventory[j].id ||
                    (!inventory[j].physicalId.empty() &&
                     imports[i].id == inventory[j].physicalId) ||
                    (!imports[i].physicalId.empty() &&
                     (imports[i].physicalId == inventory[j].id ||
                      imports[i].physicalId == inventory[j].physicalId)))
                    candidates.push_back(j);
            if (candidates.size() != 1)
                throw std::invalid_argument("Import camera '" + imports[i].id +
                                            "' is unmatched or ambiguous");
            matches[i] = candidates.front();
        }
        if (!used.insert(matches[i]).second)
            throw std::invalid_argument("Import contains duplicate matches for camera '" +
                                        imports[i].id + "'");
    }
    return matches;
}
