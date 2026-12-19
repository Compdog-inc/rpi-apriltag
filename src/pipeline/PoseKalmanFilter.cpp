#include "pipeline/PoseKalmanFilter.h"
#include "pipeline/PoseMath.h"
#include "pipeline/PoseNoiseLimits.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace
{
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
    const auto evidenceNoise = temporalNoise(timestamp, measurement, standardDeviations);
    auto noise = evidenceNoise;
    for (size_t i = 0; i < noise.size(); ++i)
        noise[i] = std::max(standardDeviations[i], boundedPoseStandardDeviation(i, noise[i]));

    if (!lastUpdate)
    {
        for (size_t i = 0; i < axes.size(); ++i)
        {
            axes[i].initialize(values[i], noise[i], i >= 3);
        }
        lastUpdate = timestamp;
        return true;
    }

    const double elapsed = std::chrono::duration<double>(timestamp - *lastUpdate).count();
    auto predicted = axes;
    double innovationDistance = 0.0;
    for (size_t i = 0; i < axes.size(); ++i)
    {
        auto &axis = predicted[i];
        axis.predict(elapsed, evidenceNoise[i], i >= 3);
        const double variance = noise[i] * noise[i];
        innovationDistance += axis.innovationDistance(values[i], variance, i >= 3);
    }

    if (innovationDistance > 30.0)
        return false;

    for (size_t i = 0; i < axes.size(); ++i)
    {
        const double variance = noise[i] * noise[i];
        predicted[i].correct(values[i], variance, evidenceNoise[i] * evidenceNoise[i], i >= 3);
    }
    axes = std::move(predicted);
    lastUpdate = timestamp;
    return true;
}

PoseKalmanFilter::StandardDeviations PoseKalmanFilter::temporalNoise(
    TimePoint timestamp, const Pose3d &measurement, const StandardDeviations &standardDeviations) const
{
    struct Observation
    {
        TimePoint timestamp;
        pose_math::Components values;
    };
    std::vector<Observation> observations;
    for (auto sample = samples.rbegin(); sample != samples.rend(); ++sample)
    {
        if (sample->timestamp >= timestamp)
            continue;
        if (timestamp - sample->timestamp > std::chrono::seconds(1) || observations.size() >= 24)
            break;
        observations.push_back({sample->timestamp, pose_math::components(sample->measurement)});
    }
    std::reverse(observations.begin(), observations.end());
    observations.push_back({timestamp, pose_math::components(measurement)});

    // Second differences remove constant velocity; the median resists occasional pose flips.
    std::array<std::vector<double>, 6> deviations;
    for (size_t i = 2; i < observations.size(); ++i)
    {
        const double before = std::chrono::duration<double>(
            observations[i - 1].timestamp - observations[i - 2].timestamp).count();
        const double after = std::chrono::duration<double>(
            observations[i].timestamp - observations[i - 1].timestamp).count();
        if (before < 0.005 || after < 0.005 || before > 0.15 || after > 0.15 ||
            after / before < 0.5 || after / before > 2.0)
            continue;
        const double ratio = after / before;
        const double scale = std::sqrt(1.0 + (1.0 + ratio) * (1.0 + ratio) + ratio * ratio);
        for (size_t axis = 0; axis < deviations.size(); ++axis)
        {
            double first = observations[i - 1].values[axis] - observations[i - 2].values[axis];
            double second = observations[i].values[axis] - observations[i - 1].values[axis];
            if (axis >= 3)
            {
                first = std::remainder(first, 2.0 * std::numbers::pi);
                second = std::remainder(second, 2.0 * std::numbers::pi);
            }
            deviations[axis].push_back(std::abs(second - ratio * first) / scale);
        }
    }

    auto result = standardDeviations;
    for (size_t axis = 0; axis < deviations.size(); ++axis)
    {
        auto &values = deviations[axis];
        if (values.size() < 7)
            continue;
        const auto middle = values.begin() + values.size() / 2;
        std::nth_element(values.begin(), middle, values.end());
        const double measured = *middle / 0.6744897501960817;
        result[axis] = std::max(result[axis], measured);
    }
    return result;
}

void PoseKalmanFilter::rebuildPoseHistory()
{
    poseHistory.clear();
    for (const auto &sample : samples)
    {
        std::array<double, 6> values{};
        for (size_t i = 0; i < values.size(); ++i)
            values[i] = sample.state[i].position(0.0, i >= 3);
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
        values[i] = axes[i].position(dt, i >= 3);
    return pose_math::pose(values);
}

std::optional<PoseKalmanFilter::TimePoint> PoseKalmanFilter::lastMeasurementTime() const
{
    return lastUpdate;
}
