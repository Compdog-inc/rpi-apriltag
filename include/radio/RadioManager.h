#pragma once

#include <atomic>
#include <memory>
#include <thread>

#include "control/GlobalSettings.h"

class RadioManager {
public:
    explicit RadioManager(std::shared_ptr<GlobalSettings> settings);
    bool isRadioEnabled() const {
        return radioEnabled;
    }

private:
    std::atomic_bool radioEnabled{false};
    std::shared_ptr<GlobalSettings> settings;
    std::jthread radioThread;
};