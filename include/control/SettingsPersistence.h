#pragma once

#include <chrono>
#include <optional>

class SettingsPersistence {
public:
    using Clock = std::chrono::steady_clock;
    void mark() {
        deadline = Clock::now() + std::chrono::seconds(1);
    }
    bool pending() const {
        return deadline.has_value();
    }
    bool due() const {
        return deadline && Clock::now() >= *deadline;
    }
    void clear() {
        deadline.reset();
    }

private:
    std::optional<Clock::time_point> deadline;
};
