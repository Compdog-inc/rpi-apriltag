#include "pipeline/PoseObservationMatcher.h"

#include "MinimumCostAssignment.h"
#include "PoseCandidates.h"
#include "pipeline/PoseMath.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace
{
    using pose_matching::Candidate;
    using pose_matching::candidatesFor;
    using pose_matching::initialPose;
    using pose_matching::plausibility;

    std::pair<double, double> imageCenter(const CameraDetectionObject &object,
                                          const CalibratedCamera &camera)
    {
        double x = 0.0, y = 0.0;
        for (const auto &[cornerX, cornerY] : object.corners)
        {
            x += cornerX;
            y += cornerY;
        }
        return {x / (4.0 * std::max<int>(1, camera.getWidth())),
                y / (4.0 * std::max<int>(1, camera.getHeight()))};
    }

}

PoseObservationMatcher::Match PoseObservationMatcher::match(
    const std::string &cameraId, const CalibratedCamera &camera,
    const CameraDetectionUpdate &update, std::vector<ApriltagPoseEstimate> &tagPoses,
    const ApriltagFieldLayout &layout, std::optional<Pose3d> seed)
{
    Match result;
    result.cameraId = cameraId;
    const auto timestamp = update.captureTime;
    std::vector<std::vector<Candidate>> candidates;
    candidates.reserve(tagPoses.size());
    for (const auto &tag : tagPoses)
        candidates.push_back(candidatesFor(tag, camera, layout, seed.has_value()));
    if (!seed)
        seed = initialPose(candidates);
    if (!seed)
        return result;
    result.seed = seed;

    auto &previous = associations[cameraId];
    std::vector<bool> used(previous.size(), false);
    std::vector<Association> next;
    std::vector<ApriltagPoseEstimate> matched;
    struct MatchRow
    {
        size_t tagIndex;
        size_t oldIndex;
        double x;
        double y;
        const Candidate *incumbent;
    };
    std::vector<MatchRow> rows;
    std::vector<std::pair<uint8_t, uint8_t>> identities;
    for (size_t i = 0; i < tagPoses.size(); ++i)
    {
        const auto &tag = tagPoses[i];
        const auto &options = candidates[i];
        if (options.empty() || tag.cameraObjectIndex >= update.objects.size())
            continue;
        const auto [x, y] = imageCenter(update.objects[tag.cameraObjectIndex], camera);
        size_t oldIndex = previous.size();
        double nearest = 0.15;
        for (size_t j = 0; j < previous.size(); ++j)
        {
            const auto &old = previous[j];
            const double distance = std::hypot(x - old.x, y - old.y);
            if (!used[j] && old.id == tag.id && timestamp >= old.timestamp &&
                timestamp - old.timestamp < std::chrono::seconds(1) && distance < nearest)
            {
                nearest = distance;
                oldIndex = j;
            }
        }

        const Candidate *incumbent = nullptr;
        if (oldIndex < previous.size())
        {
            used[oldIndex] = true;
            double closest = std::numeric_limits<double>::infinity();
            for (const auto &candidate : options)
            {
                if (candidate.discriminator != previous[oldIndex].discriminator)
                    continue;
                const double distance = pose_math::planarDistance(previous[oldIndex].pose, candidate.robotPose);
                if (distance < closest)
                {
                    closest = distance;
                    incumbent = &candidate;
                }
            }
        }
        rows.push_back({i, oldIndex, x, y, incumbent});
        for (const auto &candidate : options)
        {
            const auto identity = std::pair{tag.id, candidate.discriminator};
            if (std::find(identities.begin(), identities.end(), identity) == identities.end())
                identities.push_back(identity);
        }
    }

    constexpr double unmatchedCost = 5.0;
    std::vector<std::vector<double>> costs(
        rows.size(), std::vector<double>(identities.size() + rows.size(), unmatchedCost));
    std::vector<std::vector<const Candidate *>> choices(
        rows.size(), std::vector<const Candidate *>(identities.size(), nullptr));
    for (size_t i = 0; i < rows.size(); ++i)
    {
        const auto &row = rows[i];
        const auto &tag = tagPoses[row.tagIndex];
        for (const auto &candidate : candidates[row.tagIndex])
        {
            const auto identity = std::pair{tag.id, candidate.discriminator};
            const size_t column = static_cast<size_t>(
                std::find(identities.begin(), identities.end(), identity) - identities.begin());
            const double score = pose_math::planarDistance(*seed, candidate.robotPose) +
                                 0.25 * plausibility(candidate) +
                                 0.15 * std::log1p(candidate.reprojectionError) +
                                 (row.incumbent && row.incumbent != &candidate ? 0.25 : 0.0);
            if (!choices[i][column] || score < costs[i][column])
            {
                choices[i][column] = &candidate;
                costs[i][column] = score;
            }
        }
        for (size_t j = 0; j < identities.size(); ++j)
            if (!choices[i][j])
                costs[i][j] = 1e6;
    }

    const auto assignment = minimumCostAssignment(costs);
    for (size_t i = 0; i < rows.size(); ++i)
    {
        const auto &row = rows[i];
        const size_t column = assignment[i];
        if (column >= identities.size() || !choices[i][column])
        {
            if (row.oldIndex < previous.size())
                used[row.oldIndex] = false;
            continue;
        }
        auto &tag = tagPoses[row.tagIndex];
        const Candidate *best = choices[i][column];
        tag.discriminator = best->discriminator;
        if (best->alternate)
        {
            std::swap(tag.poseBest, tag.poseAlt);
            std::swap(tag.errorBest, tag.errorAlt);
        }
        tag.ambiguityResolved = true;
        matched.push_back(tag);
        next.push_back({tag.id, tag.discriminator, row.x, row.y, best->robotPose, timestamp});
    }

    result.tags = std::move(matched);
    result.replaceAssociations = std::none_of(previous.begin(), previous.end(),
        [&](const Association &old) { return old.timestamp > timestamp; });
    if (result.replaceAssociations)
    {
        for (size_t j = 0; j < previous.size(); ++j)
            if (!used[j] && timestamp - previous[j].timestamp < std::chrono::seconds(1))
                next.push_back(previous[j]);
        result.associations = std::move(next);
    }
    return result;
}

void PoseObservationMatcher::commit(Match &&match)
{
    if (match.replaceAssociations)
        associations[match.cameraId] = std::move(match.associations);
}
