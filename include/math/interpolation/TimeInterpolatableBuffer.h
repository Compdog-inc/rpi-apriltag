#pragma once

#include <algorithm>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

#include "units.h"

template <typename T>
class TimeInterpolatableBuffer {
public:
    TimeInterpolatableBuffer(units::time::second_t historyDuration,
                             std::function<T(const T&, const T&, double)> interpolator)
        : historyDuration(historyDuration), interpolator(interpolator) {}

    void addSample(units::time::second_t timestamp, const T& value) {
        if (buffer.empty() || timestamp > buffer.back().first) {
            // If sample is newer than the last sample, append to end
            buffer.emplace_back(timestamp, value);
        } else {
            // Insert sample in the correct position
            auto it = std::lower_bound(buffer.begin(), buffer.end(), timestamp,
                                       [](const std::pair<units::time::second_t, T>& sample,
                                          units::time::second_t ts) { return sample.first < ts; });

            if (it != buffer.end() && it->first == timestamp) {
                // If a sample with the same timestamp already exists, replace it
                it->second = value;
            } else {
                buffer.insert(it, std::make_pair(timestamp, value));
            }
        }

        // Remove old samples outside the history duration
        while (!buffer.empty() && (timestamp - buffer.front().first) > historyDuration) {
            buffer.erase(buffer.begin());
        }
    }

    void clear() {
        buffer.clear();
    }

    std::optional<T> sampleAt(units::time::second_t timestamp) const {
        if (buffer.empty()) return std::nullopt;

        // If the requested timestamp is before the first sample, return the first
        // sample
        if (timestamp <= buffer.front().first) return buffer.front().second;

        // If the requested timestamp is after the last sample, return the last
        // sample
        if (timestamp >= buffer.back().first) return buffer.back().second;

        // Find the two samples surrounding the requested timestamp
        for (size_t i = 1; i < buffer.size(); ++i) {
            if (buffer[i].first >= timestamp) {
                const auto& [t0, v0] = buffer[i - 1];
                const auto& [t1, v1] = buffer[i];

                double alpha =
                    (timestamp - t0).template to<double>() / (t1 - t0).template to<double>();
                return interpolator(v0, v1, alpha);
            }
        }

        return std::nullopt;  // order of entries in buffer got messed up somehow
    }

    std::optional<T> oldestSample() const {
        if (buffer.empty()) return std::nullopt;
        return buffer.front().second;
    }

    std::optional<T> latestSample() const {
        if (buffer.empty()) return std::nullopt;
        return buffer.back().second;
    }

    const std::vector<std::pair<units::time::second_t, T>>& getBuffer() const {
        return buffer;
    }

    bool hasTimestamp(units::time::second_t timestamp) const {
        if (buffer.empty()) return false;

        // If latest value - history duration is older than timestamp
        return buffer.front().first - historyDuration <= timestamp;
    }

private:
    units::time::second_t historyDuration;
    std::vector<std::pair<units::time::second_t, T>> buffer;
    std::function<T(const T&, const T&, double)> interpolator;
};