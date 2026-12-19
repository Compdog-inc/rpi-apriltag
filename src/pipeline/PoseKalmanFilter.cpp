#include "pipeline/PoseKalmanFilter.h"
#include "pipeline/PoseMath.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace
{
    double wrapAngle(double value)
    {
        return std::remainder(value, 2.0 * std::numbers::pi);
    }

    units::time::second_t historyTime(PoseKalmanFilter::TimePoint timestamp)
    {
        return units::time::second_t(
            std::chrono::duration<double>(timestamp.time_since_epoch()).count());
    }
}

bool PoseKalmanFilter::update(TimePoint timestamp, const Pose3d &measurement,
                              const StandardDeviations &standardDeviations)
{
    if (baselineTime && timestamp <= *baselineTime)
        return false;
    if (lastUpdate && timestamp <= *lastUpdate)
    {
        const auto position = std::lower_bound(samples.begin(), samples.end(), timestamp,
            [](const Sample &sample, TimePoint time) { return sample.timestamp < time; });
        if (position != samples.end() && position->timestamp == timestamp)
            return false;
        const size_t index = static_cast<size_t>(position - samples.begin());
        const auto savedAxes = axes;
        const auto savedTime = lastUpdate;
        const auto savedSamples = samples;
        const auto later = std::vector<Sample>(position, samples.end());
        if (index == 0)
        {
            axes = baselineAxes;
            lastUpdate = baselineTime;
        }
        else
        {
            axes = samples[index - 1].state;
            lastUpdate = samples[index - 1].timestamp;
        }
        if (!updateOrdered(timestamp, measurement, standardDeviations))
        {
            axes = savedAxes;
            lastUpdate = savedTime;
            return false;
        }
        samples.erase(samples.begin() + index, samples.end());
        samples.push_back({timestamp, measurement, standardDeviations, axes});
        for (const auto &sample : later)
        {
            if (!updateOrdered(sample.timestamp, sample.measurement, sample.standardDeviations))
            {
                axes = savedAxes;
                lastUpdate = savedTime;
                samples = savedSamples;
                return false;
            }
            samples.push_back({sample.timestamp, sample.measurement, sample.standardDeviations, axes});
        }
    }
    else
    {
        if (!updateOrdered(timestamp, measurement, standardDeviations))
            return false;
        samples.push_back({timestamp, measurement, standardDeviations, axes});
    }

    while (samples.size() > 1 && *lastUpdate - samples.front().timestamp > std::chrono::seconds(1))
    {
        baselineAxes = samples.front().state;
        baselineTime = samples.front().timestamp;
        samples.erase(samples.begin());
    }
    rebuildPoseHistory();
    return true;
}

bool PoseKalmanFilter::updateOrdered(TimePoint timestamp, const Pose3d &measurement,
                                     const StandardDeviations &standardDeviations)
{
    const auto values = pose_math::components(measurement);
    for (size_t i = 0; i < axes.size(); ++i)
        if (!std::isfinite(values[i]) || !std::isfinite(standardDeviations[i]) ||
            standardDeviations[i] <= 0.0)
            return false;
    if (lastUpdate && timestamp <= *lastUpdate)
        return false;

    if (!lastUpdate)
    {
        for (size_t i = 0; i < axes.size(); ++i)
        {
            axes[i].state << values[i], 0.0;
            axes[i].covariance.setZero();
            axes[i].covariance(0, 0) = standardDeviations[i] * standardDeviations[i];
            axes[i].covariance(1, 1) = i < 3 ? 1.0 : 4.0;
        }
        lastUpdate = timestamp;
        return true;
    }

    const double elapsed = std::chrono::duration<double>(timestamp - *lastUpdate).count();
    const double dt = std::min(elapsed, 1.0);
    auto predicted = axes;
    double innovationDistance = 0.0;
    std::array<double, 6> residuals{};
    for (size_t i = 0; i < axes.size(); ++i)
    {
        auto &axis = predicted[i];
        if (elapsed > 1.0)
            axis.state[1] = 0.0;
        Eigen::Matrix2d transition;
        transition << 1.0, dt, 0.0, 1.0;
        const double acceleration = i < 3 ? 2.0 : 4.0;
        Eigen::Vector2d accelerationModel(0.5 * dt * dt, dt);
        axis.state = transition * axis.state;
        axis.covariance = transition * axis.covariance * transition.transpose() +
                          acceleration * acceleration * accelerationModel * accelerationModel.transpose();
        if (elapsed > 1.0)
            axis.covariance(0, 0) += (elapsed - 1.0) * (i < 3 ? 0.25 : 0.5);
        residuals[i] = values[i] - axis.state[0];
        if (i >= 3)
            residuals[i] = wrapAngle(residuals[i]);
        const double variance = standardDeviations[i] * standardDeviations[i];
        innovationDistance += residuals[i] * residuals[i] / (axis.covariance(0, 0) + variance);
    }

    if (innovationDistance > 30.0)
        return false;

    for (size_t i = 0; i < axes.size(); ++i)
    {
        auto &axis = predicted[i];
        const double variance = standardDeviations[i] * standardDeviations[i];
        const Eigen::Vector2d gain = axis.covariance.col(0) / (axis.covariance(0, 0) + variance);
        axis.state += gain * residuals[i];
        Eigen::Matrix2d correction = Eigen::Matrix2d::Identity();
        correction.col(0) -= gain;
        axis.covariance = correction * axis.covariance * correction.transpose() +
                          variance * gain * gain.transpose();
        if (i >= 3)
            axis.state[0] = wrapAngle(axis.state[0]);
    }
    axes = std::move(predicted);
    lastUpdate = timestamp;
    return true;
}

void PoseKalmanFilter::rebuildPoseHistory()
{
    poseHistory.clear();
    for (const auto &sample : samples)
    {
        std::array<double, 6> values{};
        for (size_t i = 0; i < values.size(); ++i)
            values[i] = sample.state[i].state[0];
        poseHistory.addSample(historyTime(sample.timestamp), pose_math::pose(values));
    }
}

std::optional<Pose3d> PoseKalmanFilter::poseAt(TimePoint timestamp) const
{
    if (!lastUpdate)
        return std::nullopt;
    if (timestamp < *lastUpdate)
    {
        if (samples.empty() || timestamp < samples.front().timestamp)
            return std::nullopt;
        return poseHistory.sampleAt(historyTime(timestamp));
    }
    const double elapsed = std::chrono::duration<double>(timestamp - *lastUpdate).count();
    const double dt = elapsed > 1.0 ? 0.0 : std::clamp(elapsed, 0.0, 0.2);
    std::array<double, 6> values{};
    for (size_t i = 0; i < axes.size(); ++i)
        values[i] = axes[i].state[0] + dt * axes[i].state[1];
    return pose_math::pose(values);
}

std::optional<PoseKalmanFilter::TimePoint> PoseKalmanFilter::lastMeasurementTime() const
{
    return lastUpdate;
}
