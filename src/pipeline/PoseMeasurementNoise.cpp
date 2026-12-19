#include "pipeline/PoseMeasurementNoise.h"

#include <algorithm>
#include <cmath>

PoseKalmanFilter::StandardDeviations estimatePoseMeasurementNoise(
    const EstimatedRobotPose &estimate, const std::vector<ApriltagPoseEstimate> &tagPoses,
    const CalibratedCamera &camera)
{
    double error = 0.0;
    double pixelSize = 0.0;
    size_t count = 0;
    for (const auto &used : estimate.usedTags)
    {
        for (const auto &tag : tagPoses)
        {
            if (tag.id == used.detection.id && tag.discriminator == used.discriminator)
            {
                error += std::max(0.0, tag.errorBest);
                if (std::isfinite(used.detection.area) && used.detection.area > 0.0)
                    pixelSize += std::sqrt(used.detection.area *
                                           camera.getWidth() * camera.getHeight());
                ++count;
                break;
            }
        }
    }
    const double distance = std::max(0.0, estimate.averageTagDistance.value());
    const double quality = count ? error / count : 0.0;
    const double independentTags = std::sqrt(static_cast<double>(std::max<size_t>(1, count)));
    const double pixels = count ? pixelSize / count : 0.0;
    const double pixelUncertainty = pixels > 0.0 ? 1.0 / std::max(2.0, pixels) : 0.0;
    // These are conservative image-space uncertainty estimates, not camera calibration.
    const double position = std::clamp((0.025 + 0.025 * distance * distance +
                                        0.006 * quality + distance * pixelUncertainty) /
                                           independentTags, 0.02, 1.0);
    const double angle = std::clamp((0.05 + 0.06 * distance * distance +
                                     0.01 * quality + 1.5 * pixelUncertainty) /
                                        independentTags, 0.04, 1.5);
    return {position, position, position * 1.5, angle * 1.5, angle * 1.5, angle};
}
