#pragma once

#include <array>
#include <chrono>
#include <optional>
#include <vector>

#include <Eigen/Core>

#include "math/geometry/Pose3d.h"
#include "math/interpolation/TimeInterpolatableBuffer.h"

class PoseKalmanFilter
{
public:
    using TimePoint = std::chrono::steady_clock::time_point;
    using StandardDeviations = std::array<double, 6>;

    bool update(TimePoint timestamp, const Pose3d &measurement,
                const StandardDeviations &standardDeviations);
    std::optional<Pose3d> poseAt(TimePoint timestamp) const;
    std::optional<TimePoint> lastMeasurementTime() const;

private:
    struct Axis
    {
        Eigen::Vector2d state = Eigen::Vector2d::Zero();
        Eigen::Matrix2d covariance = Eigen::Matrix2d::Identity();
    };

    struct Sample
    {
        TimePoint timestamp;
        Pose3d measurement;
        StandardDeviations standardDeviations;
        std::array<Axis, 6> state;
    };

    bool updateOrdered(TimePoint timestamp, const Pose3d &measurement,
                       const StandardDeviations &standardDeviations);
    void rebuildPoseHistory();

    std::array<Axis, 6> axes;
    std::optional<TimePoint> lastUpdate;
    std::array<Axis, 6> baselineAxes;
    std::optional<TimePoint> baselineTime;
    std::vector<Sample> samples;
    TimeInterpolatableBuffer<Pose3d> poseHistory{units::time::second_t(1.0), Pose3d::interpolate};
};
