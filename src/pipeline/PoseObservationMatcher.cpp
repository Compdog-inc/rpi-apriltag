#include "pipeline/PoseObservationMatcher.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

#include "MinimumCostAssignment.h"
#include "PoseCandidates.h"
#include "pipeline/PoseMath.h"

namespace {
    using pose_matching::Candidate;
    using pose_matching::candidatesFor;
    using pose_matching::initialPose;
    using pose_matching::plausibility;

    std::pair<double, double> imageCenter(const CameraDetectionObject& object,
                                          const CalibratedCamera& camera) {
        double x = 0.0, y = 0.0;
        for (const auto& [cornerX, cornerY] : object.corners) {
            x += cornerX;
            y += cornerY;
        }
        return {x / (4.0 * std::max<int>(1, camera.getWidth())),
                y / (4.0 * std::max<int>(1, camera.getHeight()))};
    }

    bool nearbyFaces(const Pose3d& first, const Pose3d& second) {
        const auto a = pose_math::components(first), b = pose_math::components(second);
        return std::hypot(a[0] - b[0], a[1] - b[1]) < 0.5 &&
               pose_math::angleDifference(a[5], b[5]) > std::numbers::pi / 4.0;
    }

    double fieldFaceVisibility(const Pose3d& face, const CalibratedCamera& camera,
                               const Pose3d& seed) {
        const auto fieldCamera = Pose3d(seed).wpilibPlus(camera.getRobotToCamera());
        const auto position = pose_math::components(face);
        const double dx = fieldCamera.getX().value() - position[0];
        const double dy = fieldCamera.getY().value() - position[1];
        const double distance = std::hypot(dx, dy);
        if (distance < 0.05) return 0.0;
        return (dx * std::cos(position[5]) + dy * std::sin(position[5])) / distance;
    }

    std::optional<double> faceVisibility(uint8_t id, uint8_t discriminator,
                                         const ApriltagFieldLayout& layout,
                                         const CalibratedCamera& camera, const Pose3d& seed) {
        const auto face = layout.getTagPose(id, discriminator);
        if (!face) return std::nullopt;
        const auto& tags = layout.getAllTags();
        if (std::none_of(tags.begin(), tags.end(), [&](const auto& other) {
                return other.id == id && other.discriminator != discriminator &&
                       nearbyFaces(*face, other.pose);
            }))
            return std::nullopt;
        return fieldFaceVisibility(*face, camera, seed);
    }

    bool discriminatorChange(const Candidate& previous, const Candidate& candidate, uint8_t id,
                             const ApriltagFieldLayout& layout) {
        if (previous.discriminator == candidate.discriminator) return false;
        const auto oldFace = layout.getTagPose(id, previous.discriminator);
        const auto newFace = layout.getTagPose(id, candidate.discriminator);
        return oldFace && newFace && nearbyFaces(*oldFace, *newFace);
    }

    double faceMatchingCost(const Candidate& candidate, const ApriltagPoseEstimate& tag,
                            const CameraDetectionUpdate& update, const ApriltagFieldLayout& layout,
                            const CalibratedCamera& camera, const Pose3d& seed) {
        const auto field = layout.getTagPose(tag.id, candidate.discriminator);
        if (!field || tag.cameraObjectIndex >= update.objects.size())
            return pose_math::planarDistance(seed, candidate.robotPose);
        const auto seedValues = pose_math::components(seed);
        const auto candidateValues = pose_math::components(candidate.robotPose);
        const auto& transform = candidate.alternate ? tag.poseAlt : tag.poseBest;
        const Rotation2d heading{radian_t(seedValues[5])};
        const auto bearing = Translation3d(transform.getTranslation().magnitude(),
                                           -update.objects[tag.cameraObjectIndex].centerYawPitch)
                                 .rotateBy(camera.getRobotToCamera().getRotation())
                                 .toTranslation2d()
                                 .rotateBy(heading);
        const auto mounting =
            camera.getRobotToCamera().getTranslation().toTranslation2d().rotateBy(heading);
        const double dx = field->getX().value() - bearing.getX().value() - mounting.getX().value() -
                          seedValues[0];
        const double dy = field->getY().value() - bearing.getY().value() - mounting.getY().value() -
                          seedValues[1];
        // A noisy tag orientation can rotate a distant tag-to-robot vector around the goal; use
        // image bearing for position.
        const double yaw = std::min(pose_math::angleDifference(seedValues[5], candidateValues[5]),
                                    std::numbers::pi / 4.0);
        return std::hypot(dx, dy) + 0.2 * yaw;
    }

    double branchCost(const Candidate& candidate, const Pose3d& seed) {
        return pose_math::planarDistance(seed, candidate.robotPose) +
               0.25 * plausibility(candidate);
    }

    double transformDistance(const Transform3d& first, const Transform3d& second) {
        return (first.getTranslation() - second.getTranslation()).magnitude().value() +
               0.3 * first.getRotation().getQuaternion().angularDistance(
                         second.getRotation().getQuaternion());
    }

    std::vector<const Candidate*> selectedBranches(const std::vector<Candidate>& options,
                                                   const ApriltagPoseEstimate& tag,
                                                   const std::optional<Pose3d>& seed,
                                                   const std::optional<Transform3d>& previous,
                                                   const std::optional<Pose3d>& previousPose) {
        std::vector<const Candidate*> selected;
        const auto cost = [&](const Candidate& candidate) { return branchCost(candidate, *seed); };
        const double ambiguityThreshold =
            tag.poseBest.getTranslation().magnitude().value() >= 0.5 ? 0.7 : 0.8;
        const double reprojectionGap = tag.errorAlt - tag.errorBest;
        const bool comparableErrors =
            std::isfinite(reprojectionGap) &&
            reprojectionGap <= std::max(0.25, 0.5 * std::max(0.0, tag.errorBest));
        const double bestContinuity = previous ? transformDistance(tag.poseBest, *previous) : 0.0;
        const double alternateContinuity =
            previous ? transformDistance(tag.poseAlt, *previous) : 0.0;
        const bool seedMoved =
            seed && previousPose && pose_math::planarDistance(*seed, *previousPose) > 0.25;
        for (const auto& candidate : options) {
            auto current =
                std::find_if(selected.begin(), selected.end(), [&](const Candidate* value) {
                    return value->discriminator == candidate.discriminator;
                });
            if (current == selected.end()) {
                selected.push_back(&candidate);
                continue;
            }
            if (!candidate.alternate || !seed) continue;
            if (previous && comparableErrors && !seedMoved) {
                if (bestContinuity + 0.15 < alternateContinuity) continue;
                if (alternateContinuity + 0.15 < bestContinuity) {
                    *current = &candidate;
                    continue;
                }
            }
            if (tag.getAmbiguity() < ambiguityThreshold) continue;
            const double yaw = pose_math::angleDifference(
                pose_math::components(*seed)[5], pose_math::components(candidate.robotPose)[5]);
            if (yaw > 75.0 * std::numbers::pi / 180.0) continue;
            if (cost(candidate) + 0.15 < cost(**current)) *current = &candidate;
        }
        return selected;
    }
}  // namespace

PoseObservationMatcher::Match PoseObservationMatcher::match(
    const std::string& cameraId, const CalibratedCamera& camera,
    const CameraDetectionUpdate& update, std::vector<ApriltagPoseEstimate>& tagPoses,
    const ApriltagFieldLayout& layout, std::optional<Pose3d> seed) {
    Match result;
    result.cameraId = cameraId;
    const auto timestamp = update.captureTime;
    const bool hasTemporalSeed = seed.has_value();
    std::vector<std::vector<Candidate>> candidates;
    candidates.reserve(tagPoses.size());
    for (const auto& tag : tagPoses)
        candidates.push_back(candidatesFor(tag, camera, layout, hasTemporalSeed));
    if (!seed) seed = initialPose(candidates);
    if (!seed) return result;
    result.seed = seed;

    auto& previous = associations[cameraId];
    std::vector<bool> used(previous.size(), false);
    std::vector<Association> next;
    std::vector<ApriltagPoseEstimate> matched;
    struct MatchRow {
        size_t tagIndex;
        size_t oldIndex;
        double x;
        double y;
        const Candidate* incumbent;
        std::vector<const Candidate*> branches;
    };
    std::vector<MatchRow> rows;
    std::vector<std::pair<uint8_t, uint8_t>> identities;
    for (size_t i = 0; i < tagPoses.size(); ++i) {
        const auto& tag = tagPoses[i];
        const auto& options = candidates[i];
        if (options.empty() || tag.cameraObjectIndex >= update.objects.size()) continue;
        const auto [x, y] = imageCenter(update.objects[tag.cameraObjectIndex], camera);
        size_t oldIndex = previous.size();
        double nearest = 0.15;
        for (size_t j = 0; j < previous.size(); ++j) {
            const auto& old = previous[j];
            const double distance = std::hypot(x - old.x, y - old.y);
            if (!used[j] && old.id == tag.id && timestamp >= old.timestamp &&
                timestamp - old.timestamp < std::chrono::seconds(1) && distance < nearest) {
                nearest = distance;
                oldIndex = j;
            }
        }

        const auto previousTransform = oldIndex < previous.size()
                                           ? std::optional<Transform3d>(previous[oldIndex].tagPose)
                                           : std::nullopt;
        const auto previousPose = oldIndex < previous.size()
                                      ? std::optional<Pose3d>(previous[oldIndex].pose)
                                      : std::nullopt;
        auto branches = selectedBranches(options, tag, hasTemporalSeed ? seed : std::nullopt,
                                         previousTransform, previousPose);
        const Candidate* incumbent = nullptr;
        if (oldIndex < previous.size()) {
            used[oldIndex] = true;
            double closest = std::numeric_limits<double>::infinity();
            for (const auto* candidate : branches) {
                if (candidate->discriminator != previous[oldIndex].discriminator) continue;
                const double distance = pose_math::planarDistance(
                    hasTemporalSeed ? *seed : previous[oldIndex].pose, candidate->robotPose);
                if (distance < closest) {
                    closest = distance;
                    incumbent = candidate;
                }
            }
        }
        rows.push_back({i, oldIndex, x, y, incumbent, std::move(branches)});
        for (const auto& candidate : options) {
            const auto identity = std::pair{tag.id, candidate.discriminator};
            if (std::find(identities.begin(), identities.end(), identity) == identities.end())
                identities.push_back(identity);
        }
    }

    constexpr double unmatchedCost = 5.0;
    std::vector<std::vector<double>> costs(
        rows.size(), std::vector<double>(identities.size() + rows.size(), unmatchedCost));
    std::vector<std::vector<const Candidate*>> choices(
        rows.size(), std::vector<const Candidate*>(identities.size(), nullptr));
    for (size_t i = 0; i < rows.size(); ++i) {
        const auto& row = rows[i];
        const auto& tag = tagPoses[row.tagIndex];
        for (const auto* branch : row.branches) {
            const auto& candidate = *branch;
            const auto identity = std::pair{tag.id, candidate.discriminator};
            const size_t column = static_cast<size_t>(
                std::find(identities.begin(), identities.end(), identity) - identities.begin());
            const auto visibility =
                hasTemporalSeed
                    ? faceVisibility(tag.id, candidate.discriminator, layout, camera, *seed)
                    : std::nullopt;
            if (visibility && *visibility < -0.15) continue;
            const double poseCost =
                visibility ? faceMatchingCost(candidate, tag, update, layout, camera, *seed)
                           : pose_math::planarDistance(*seed, candidate.robotPose);
            const double plausibilityCost = plausibility(candidate);
            double score =
                poseCost +
                0.25 * (visibility ? std::min(plausibilityCost, 0.5) : plausibilityCost) +
                0.15 * std::log1p(candidate.reprojectionError);
            if (visibility) score += 0.35 * (1.0 - *visibility);
            if (row.incumbent && row.incumbent->discriminator != candidate.discriminator) {
                const auto previousVisibility =
                    hasTemporalSeed ? faceVisibility(tag.id, row.incumbent->discriminator, layout,
                                                     camera, *seed)
                                    : std::nullopt;
                const bool edgeSwitch = previousVisibility && visibility &&
                                        *previousVisibility < 0.25 && *visibility > 0.5;
                if (!edgeSwitch)
                    score +=
                        discriminatorChange(*row.incumbent, candidate, tag.id, layout) ? 2.0 : 0.25;
            }
            if (!choices[i][column] || score < costs[i][column]) {
                choices[i][column] = branch;
                costs[i][column] = score;
            }
        }
        for (size_t j = 0; j < identities.size(); ++j)
            if (!choices[i][j]) costs[i][j] = 1e6;
    }

    const auto assignment = minimumCostAssignment(costs);
    for (size_t i = 0; i < rows.size(); ++i) {
        const auto& row = rows[i];
        const size_t column = assignment[i];
        if (column >= identities.size() || !choices[i][column]) {
            if (row.oldIndex < previous.size()) used[row.oldIndex] = false;
            continue;
        }
        auto& tag = tagPoses[row.tagIndex];
        const Candidate* best = choices[i][column];
        tag.discriminator = best->discriminator;
        if (best->alternate) {
            std::swap(tag.poseBest, tag.poseAlt);
            std::swap(tag.errorBest, tag.errorAlt);
        }
        tag.ambiguityResolved = true;
        matched.push_back(tag);
        next.push_back(
            {tag.id, tag.discriminator, row.x, row.y, best->robotPose, tag.poseBest, timestamp});
    }

    result.tags = std::move(matched);
    result.replaceAssociations =
        std::none_of(previous.begin(), previous.end(),
                     [&](const Association& old) { return old.timestamp > timestamp; });
    if (result.replaceAssociations) {
        for (size_t j = 0; j < previous.size(); ++j)
            if (!used[j] && timestamp - previous[j].timestamp < std::chrono::seconds(1))
                next.push_back(previous[j]);
        result.associations = std::move(next);
    }
    return result;
}

void PoseObservationMatcher::commit(Match&& match) {
    if (match.replaceAssociations) associations[match.cameraId] = std::move(match.associations);
}
