#include "control/SettingsValidation.h"

#include <cassert>
#include <limits>

struct Detection
{
    double decimate = 1, blur = 0, decisionMargin = 30;
    uint8_t threads = 4;
    bool refineEdges = true, poseEstimation = false, snapRobotPoseToFloor = false,
         alwaysUseSingleTagPoseEstimation = false;
    std::string singleTagPoseAlgorithm = "closestToFloor";
};

template <typename F>
void rejects(F fn)
{
    bool failed = false;
    try { fn(); }
    catch (const std::exception &) { failed = true; }
    assert(failed);
}

int main()
{
    Detection detection;
    std::unordered_set<uint8_t> ids;
    readDetectionSettings(nlohmann::json::object(), detection, ids);
    assert(!detection.snapRobotPoseToFloor);
    readDetectionSettings({{"snapRobotPoseToFloor", true}}, detection, ids);
    assert(detection.snapRobotPoseToFloor);
    rejects([&] { readDetectionSettings({{"snapRobotPoseToFloor", 1}}, detection, ids); });
    assert(!detection.alwaysUseSingleTagPoseEstimation && detection.singleTagPoseAlgorithm == "closestToFloor");
    for (const char *algorithm : {"lowestAmbiguity", "closestToFloor", "closestToPose",
                                  "averagePose", "distanceTrigSolve"})
    {
        readDetectionSettings({{"alwaysUseSingleTagPoseEstimation", true},
                               {"singleTagPoseAlgorithm", algorithm}, {"tagIds", {0, 255}}}, detection, ids);
        assert(detection.alwaysUseSingleTagPoseEstimation && detection.singleTagPoseAlgorithm == algorithm);
        assert(ids.size() == 2 && ids.contains(0) && ids.contains(255));
    }
    rejects([&] { readDetectionSettings({{"singleTagPoseAlgorithm", "bad"}}, detection, ids); });
    rejects([&] { readDetectionSettings({{"alwaysUseSingleTagPoseEstimation", 1}}, detection, ids); });
    rejects([&] { readDetectionSettings({{"tagIds", {256}}}, detection, ids); });
    rejects([&] { readDetectionSettings({{"threads", std::numeric_limits<uint64_t>::max()}}, detection, ids); });

    const std::vector<ImportIdentity> inventory{{"logical-a", "Same", "physical-a"},
                                                 {"logical-b", "Same", "physical-b"},
                                                 {"logical-c", "Unique", "physical-c"}};
    const auto matches = resolveImportMatches(
        {{"physical-b", "Same", ""}, {"logical-a", "Same", ""},
         {"old-id", "Unique", ""}}, inventory, {});
    assert(matches[0] == 1 && matches[1] == 0 && matches[2] == 2);
    const auto physicalMatch = resolveImportMatches({{"old-id", "Same", "physical-a"}}, inventory, {});
    assert(physicalMatch[0] == 0);
    rejects([&] { resolveImportMatches({{"unknown", "Same", ""}}, inventory, {}); });
    rejects([&] { resolveImportMatches({{"logical-a", "", ""}, {"physical-a", "", ""}}, inventory, {}); });
    rejects([&] { resolveImportMatches({{"logical-a", "", ""}, {"logical-a", "", ""}}, inventory, {}); });
    rejects([&] { resolveImportMatches({{"old-id", "Unique", ""}}, inventory,
                                       {{"x", "Unique"}, {"y", "Unique"}}); });
    rejects([&] { resolveImportMatches({{"logical-a", "", "physical-b"}}, inventory, {}); });
}
