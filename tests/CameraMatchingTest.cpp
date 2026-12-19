#include "control/CameraMatching.h"
#include "control/CameraIdentityPersistence.h"

#include <cassert>

int main()
{
    {
        const nlohmann::json persisted = cameraIdentityToJson(
            {{"id", "logical-a"}, {"name", "Same"}}, "physical-a", "Front café");
        const auto loaded = nlohmann::json::parse(persisted.dump());
        const std::string logicalId = loaded.at("device").at("id");
        assert(logicalId == "logical-a");
        assert(loaded.at("physicalId") == "physical-a");
        assert(savedCameraDisplayName(loaded) == "Front café");
        assert(loaded.at("device").at("name") == "Same");
        const auto physicalId = cameraPhysicalIdFromJson(loaded, logicalId);
        const auto matches = matchCameras({{physicalId, "Same"}, {"physical-b", "Same"}},
                                          {{"physical-b", "Same"}, {"physical-a", "Same"}});
        assert(matches[0] == 1 && matches[1] == 0);

        const nlohmann::json legacy{{"device", {{"id", "legacy"}}}};
        const std::string legacyId = legacy.at("device").at("id");
        assert(cameraPhysicalIdFromJson(legacy, legacyId) == "legacy");
        assert(savedCameraDisplayName(legacy).empty());
        const auto legacyMatches = matchCameras(
            {{cameraPhysicalIdFromJson(legacy, legacyId), "Same"}, {"other", "Same"}},
            {{"legacy", "Same"}, {"other", "Same"}});
        assert(legacyMatches[0] == 0 && legacyMatches[1] == 1);
    }
    {
        for (const nlohmann::json &invalid : {nlohmann::json(""), nlohmann::json("   "),
                                              nlohmann::json("bad\nname"), nlohmann::json(42),
                                              nlohmann::json(std::string(257, 'x'))})
        {
            bool rejected = false;
            try
            {
                cameraDisplayNameFromJson(invalid);
            }
            catch (const std::invalid_argument &)
            {
                rejected = true;
            }
            assert(rejected);
        }
    }
    {
        const std::vector<CameraIdentity> saved{{"old-a", "A"}, {"old-b", "B"}};
        const auto matches = matchCameras(saved, {{"old-b", "A"}, {"old-a", "B"}});
        assert(matches[0] == 0 && matches[1] == 1);
        const auto reordered = matchCameras(saved, {{"old-a", "B"}, {"old-b", "A"}});
        assert(reordered[0] == 1 && reordered[1] == 0);
    }
    {
        // After a name match changes the physical ID, a later ambiguous name
        // still falls back to the updated physical ID.
        const std::vector<CameraIdentity> saved{{"new-a", "Same"}, {"b", "Same"}};
        const auto matches = matchCameras(saved, {{"b", "Same"}, {"new-a", "Same"}});
        assert(matches[0] == 1 && matches[1] == 0);
    }
    {
        const std::vector<CameraIdentity> saved{{"a", "Same"}, {"b", "Same"}};
        const auto matches = matchCameras(saved, {{"b", "Same"}, {"new", "Same"}, {"a", "Same"}});
        assert(matches[0] == 1 && !matches[1] && matches[2] == 0);
    }
    {
        const std::vector<CameraIdentity> saved{{"a", "Same"}};
        const auto matches = matchCameras(saved, {{"new", "Same"}, {"a", "Same"}});
        assert(!matches[0] && matches[1] == 0);
    }
    {
        const std::vector<CameraIdentity> saved{{"old", "Same"}};
        const auto matches = matchCameras(saved, {{"new", "Same"}},
                                          {{"new", "Same"}, {"", "Same"}});
        assert(!matches[0]);
    }
    {
        const std::vector<CameraIdentity> saved{{"shared", "A"}, {"shared", "B"}};
        const auto matches = matchCameras(saved, {{"shared", "Unknown"}});
        assert(!matches[0]);
        const auto moved = matchCameras(saved, {{"new", "A"}, {"shared", "Unknown"}});
        assert(moved[0] == 0 && !moved[1]);
    }
    {
        const std::vector<CameraIdentity> saved{{"a", ""}, {"b", "B"}};
        const auto matches = matchCameras(saved, {{"new", ""}, {"b", "Renamed"}});
        assert(!matches[0] && matches[1] == 1);
    }
}
