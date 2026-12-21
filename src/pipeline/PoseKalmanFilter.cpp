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
    return insert(Sample{timestamp, measurement, standardDeviations, {}});
}

bool PoseKalmanFilter::updateExternal(TimePoint timestamp, const Pose2d &pose,
                                      const std::array<double, 3> &fieldVelocity,
                                      ExternalMode mode)
{
    if (mode == ExternalMode::InternalOnly)
        return false;
    for (double value : fieldVelocity)
        if (!std::isfinite(value))
            return false;
    Sample sample{timestamp, Pose3d(pose), {0.0001, 0.0001, 0.05, 0.05, 0.05, 0.0001}, {}};
    sample.mode = mode;
    sample.velocity = fieldVelocity;
    return insert(std::move(sample));
}

bool PoseKalmanFilter::insert(Sample sample)
{
    const auto timestamp = sample.timestamp;
    const auto prior = sample.mode == ExternalMode::InternalOnly ? std::nullopt : poseAt(timestamp);
    if (baselineTime && timestamp <= *baselineTime)
        return false;
    const auto key = [](const Sample &item)
    {
        return std::pair{item.timestamp, item.mode != ExternalMode::InternalOnly};
    };
    const auto position = std::lower_bound(samples.begin(), samples.end(), key(sample),
        [&](const Sample &existing, const auto &value) { return key(existing) < value; });
    if (position != samples.end() && key(*position) == key(sample))
        return false;
    bool externalHeadingMatches = false;
    if (sample.mode == ExternalMode::InternalOnly && position != samples.end() &&
        position->timestamp == timestamp && position->mode != ExternalMode::InternalOnly)
    {
        // A same-timestamp robot heading can differ from preceding vision without being an outlier.
        const double external = pose_math::components(position->measurement)[5];
        const double vision = pose_math::components(sample.measurement)[5];
        externalHeadingMatches = std::abs(std::remainder(vision - external, 2.0 * std::numbers::pi)) < 0.1;
    }
    const auto apply = [&](const Sample &entry, bool headingMatches = false)
    {
        return entry.mode == ExternalMode::InternalOnly
                   ? updateOrdered(entry.timestamp, entry.measurement, entry.standardDeviations, headingMatches)
                   : applyExternal(entry);
    };
    if (position != samples.end())
    {
        const size_t index = static_cast<size_t>(position - samples.begin());
        const auto savedAxes = axes;
        const auto savedTime = lastUpdate;
        const auto savedSamples = samples;
        auto later = std::vector<Sample>(position, samples.end());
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
        if (!apply(sample, externalHeadingMatches))
        {
            axes = savedAxes;
            lastUpdate = savedTime;
            return false;
        }
        if (prior && sample.mode != ExternalMode::InternalOnly)
        {
            const auto before = pose_math::components(*prior);
            const double yaw = axes[5].position(0.0, true);
            const double delta = std::remainder(yaw - before[5], 2.0 * std::numbers::pi);
            const double cosine = std::cos(delta), sine = std::sin(delta);
            const double x = axes[0].position(0.0, false);
            const double y = axes[1].position(0.0, false);
            for (auto &entry : later)
            {
                if (entry.mode != ExternalMode::InternalOnly)
                    break;
                auto values = pose_math::components(entry.measurement);
                const double dx = values[0] - before[0], dy = values[1] - before[1];
                values[0] = x + cosine * dx - sine * dy;
                values[1] = y + sine * dx + cosine * dy;
                values[5] = std::remainder(values[5] + delta, 2.0 * std::numbers::pi);
                entry.measurement = pose_math::pose(values);
            }
        }
        samples.erase(samples.begin() + index, samples.end());
        sample.state = axes;
        samples.push_back(sample);
        for (auto &entry : later)
        {
            if (!apply(entry))
            {
                if (sample.mode != ExternalMode::InternalOnly &&
                    entry.mode == ExternalMode::InternalOnly)
                    continue;
                axes = savedAxes;
                lastUpdate = savedTime;
                samples = savedSamples;
                return false;
            }
            entry.state = axes;
            samples.push_back(entry);
        }
    }
    else
    {
        if (!apply(sample, externalHeadingMatches))
            return false;
        sample.state = axes;
        samples.push_back(sample);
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

bool PoseKalmanFilter::applyExternal(const Sample &sample)
{
    const auto values = pose_math::components(sample.measurement);
    if (!std::isfinite(values[0]) || !std::isfinite(values[1]) || !std::isfinite(values[5]) ||
        (lastUpdate && sample.timestamp < *lastUpdate))
        return false;
    if (!lastUpdate)
    {
        for (size_t i = 0; i < axes.size(); ++i)
            axes[i].initialize(values[i], sample.standardDeviations[i], i >= 3);
    }
    else if (sample.timestamp > *lastUpdate)
    {
        const double elapsed = std::chrono::duration<double>(sample.timestamp - *lastUpdate).count();
        for (size_t i = 0; i < axes.size(); ++i)
            axes[i].predict(elapsed, sample.standardDeviations[i], i >= 3);
    }
    constexpr std::array<size_t, 3> indices{0, 1, 5};
    for (size_t j = 0; j < indices.size(); ++j)
    {
        const size_t i = indices[j];
        if (sample.mode == ExternalMode::ExternalOnly)
        {
            axes[i].initialize(values[i], sample.standardDeviations[i], i >= 3);
            axes[i].setVelocity(sample.velocity[j]);
        }
        else
        {
            const double variance = sample.standardDeviations[i] * sample.standardDeviations[i];
            axes[i].correct(values[i], variance, variance, i >= 3);
            axes[i].correctVelocity(sample.velocity[j], 0.0001);
        }
    }
    lastUpdate = sample.timestamp;
    return true;
}

bool PoseKalmanFilter::updateOrdered(TimePoint timestamp, const Pose3d &measurement,
                                     const StandardDeviations &standardDeviations, bool externalHeadingMatches)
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
        if (i != 5 || !externalHeadingMatches)
            innovationDistance += axis.innovationDistance(values[i], variance, i >= 3);
    }

    const double gap = std::chrono::duration<double>(timestamp - *lastUpdate).count();
    const double gate = gap > 0.5 ? 600.0 : gap > 0.15 ? 500.0 : 400.0;
    if (innovationDistance > gate)
        return false;

    for (size_t i = 0; i < axes.size(); ++i)
    {
        const double variance = noise[i] * noise[i];
        predicted[i].correct(values[i], variance, evidenceNoise[i] * evidenceNoise[i], i >= 3, true);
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
        if (sample->mode != ExternalMode::InternalOnly)
            continue;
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

bool PoseKalmanFilter::hasVisionAt(TimePoint timestamp) const
{
    return std::any_of(samples.begin(), samples.end(), [&](const Sample &sample)
    {
        return sample.timestamp == timestamp && sample.mode == ExternalMode::InternalOnly;
    });
}
