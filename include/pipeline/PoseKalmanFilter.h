#pragma once

#include <array>
#include <chrono>
#include <optional>
#include <vector>

#include "math/geometry/Pose2d.h"
#include "math/geometry/Pose3d.h"
#include "math/interpolation/TimeInterpolatableBuffer.h"
#include "pipeline/AdaptivePoseAxis.h"

class PoseKalmanFilter {
public:
    using TimePoint = std::chrono::steady_clock::time_point;
    using StandardDeviations = std::array<double, 6>;
    enum class ExternalMode { InternalOnly, Filtered, ExternalOnly };

    bool update(TimePoint timestamp, const Pose3d& measurement,
                const StandardDeviations& standardDeviations);
    bool updateExternal(TimePoint timestamp, const Pose2d& pose,
                        const std::array<double, 3>& fieldVelocity, ExternalMode mode);
    std::optional<Pose3d> poseAt(TimePoint timestamp) const;
    std::optional<TimePoint> lastMeasurementTime() const;
    bool hasVisionAt(TimePoint timestamp) const;

private:
    struct Sample {
        TimePoint timestamp;
        Pose3d measurement;
        StandardDeviations standardDeviations;
        std::array<AdaptivePoseAxis, 6> state;
        ExternalMode mode = ExternalMode::InternalOnly;
        std::array<double, 3> velocity{};
    };

    bool insert(Sample sample);
    bool applyExternal(const Sample& sample);
    bool updateOrdered(TimePoint timestamp, const Pose3d& measurement,
                       const StandardDeviations& standardDeviations,
                       bool externalHeadingMatches = false);
    StandardDeviations temporalNoise(TimePoint timestamp, const Pose3d& measurement,
                                     const StandardDeviations& standardDeviations) const;
    void rebuildPoseHistory();

    std::array<AdaptivePoseAxis, 6> axes;
    std::optional<TimePoint> lastUpdate;
    std::array<AdaptivePoseAxis, 6> baselineAxes;
    std::optional<TimePoint> baselineTime;
    std::vector<Sample> samples;
    TimeInterpolatableBuffer<Pose3d> poseHistory{units::time::second_t(1.0), Pose3d::interpolate};
};
