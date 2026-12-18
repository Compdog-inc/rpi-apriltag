#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

struct CameraIdentity
{
    std::string id;
    std::string name;
};

// Each result is an index into saved, or no match. Names take priority over IDs
// only when they are nonempty and unique on both sides.
inline std::vector<std::optional<size_t>> matchCameras(
    const std::vector<CameraIdentity> &saved,
    const std::vector<CameraIdentity> &discovered,
    const std::vector<CameraIdentity> &allDiscovered)
{
    std::unordered_map<std::string, size_t> savedNames, discoveredNames, savedIds;
    for (const auto &camera : saved)
    {
        if (!camera.name.empty())
            ++savedNames[camera.name];
        if (!camera.id.empty())
            ++savedIds[camera.id];
    }
    for (const auto &camera : allDiscovered)
        if (!camera.name.empty())
            ++discoveredNames[camera.name];

    std::vector<std::optional<size_t>> matches(discovered.size());
    std::vector<bool> used(saved.size(), false);
    for (size_t i = 0; i < discovered.size(); ++i)
    {
        const auto &camera = discovered[i];
        if (camera.name.empty() || discoveredNames[camera.name] != 1 ||
            savedNames[camera.name] != 1)
            continue;
        for (size_t j = 0; j < saved.size(); ++j)
        {
            if (saved[j].name == camera.name)
            {
                matches[i] = j;
                used[j] = true;
                break;
            }
        }
    }

    for (size_t i = 0; i < discovered.size(); ++i)
    {
        if (matches[i] || discovered[i].id.empty() || savedIds[discovered[i].id] != 1)
            continue;
        std::optional<size_t> candidate;
        bool ambiguous = false;
        for (size_t j = 0; j < saved.size(); ++j)
        {
            if (!used[j] && saved[j].id == discovered[i].id)
            {
                if (candidate)
                    ambiguous = true;
                candidate = j;
            }
        }
        if (candidate && !ambiguous)
        {
            matches[i] = candidate;
            used[*candidate] = true;
        }
    }
    return matches;
}

inline std::vector<std::optional<size_t>> matchCameras(
    const std::vector<CameraIdentity> &saved,
    const std::vector<CameraIdentity> &discovered)
{
    return matchCameras(saved, discovered, discovered);
}
