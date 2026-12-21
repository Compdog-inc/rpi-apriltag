#include "PoseCandidates.h"

#include "pipeline/PoseMath.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace pose_matching
{
    double plausibility(const Candidate &candidate)
    {
        const auto values = pose_math::components(candidate.robotPose);
        return 2.0 * std::abs(values[2]) +
               0.2 * (std::abs(values[3]) + std::abs(values[4])) +
               0.04 * std::log1p(std::max(0.0, candidate.reprojectionError));
    }

    std::vector<Candidate> candidatesFor(const ApriltagPoseEstimate &tag,
                                         const CalibratedCamera &camera,
                                         const ApriltagFieldLayout &layout,
                                         bool hasTemporalSeed)
    {
        std::vector<Candidate> candidates;
        for (const auto &fieldTag : layout.getAllTags())
        {
            if (fieldTag.id != tag.id)
                continue;
            const auto add = [&](const Transform3d &pose, double error, bool alternate)
            {
                if (!std::isfinite(error) || error < 0.0)
                    return;
                Transform3d tagToRobot = -pose - camera.getRobotToCamera();
                const Pose3d robot = fieldTag.pose + tagToRobot;
                const auto translation = robot.getTranslation().getVector();
                const auto rotation = robot.getRotation().getQuaternion();
                if (translation.allFinite() && rotation.coeffs().allFinite())
                    candidates.push_back({fieldTag.discriminator, alternate, robot, error});
            };
            add(tag.poseBest, tag.errorBest, false);
            if (hasTemporalSeed && std::isfinite(tag.errorAlt) && tag.errorAlt >= 0.0)
                add(tag.poseAlt, tag.errorAlt, true);
        }
        return candidates;
    }

    std::optional<Pose3d> initialPose(const std::vector<std::vector<Candidate>> &candidates)
    {
        std::optional<Pose3d> best;
        double bestScore = std::numeric_limits<double>::infinity();
        for (const auto &group : candidates)
        {
            for (const auto &candidate : group)
            {
                double score = plausibility(candidate);
                for (const auto &other : candidates)
                {
                    if (other.empty())
                        continue;
                    double closest = std::numeric_limits<double>::infinity();
                    for (const auto &option : other)
                        closest = std::min(closest, pose_math::planarDistance(candidate.robotPose, option.robotPose) +
                                                       plausibility(option));
                    score += closest;
                }
                if (score < bestScore)
                {
                    bestScore = score;
                    best = candidate.robotPose;
                }
            }
        }
        return best;
    }
}
