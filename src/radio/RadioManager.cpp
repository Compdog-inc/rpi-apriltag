#include "radio/RadioManager.h"
#include "device/platform.h"
#include "logger.h"

RadioManager::RadioManager(std::shared_ptr<GlobalSettings> settings)
    : settings(std::move(settings))
{
    platform::setupAccessPoint();
    if (this->settings->keepRadioEnabled())
    {
        Logger::get("RadioManager")->warn("Radio is always enabled: the GPIO kill switch is ignored. Disable Keep radio enabled before competition.");
        platform::enableRadio();
        radioEnabled = true;
    }
    else
        platform::disableRadio();

    radioThread = std::jthread([this](std::stop_token stopToken)
                               {
        auto graceUntil = std::chrono::steady_clock::time_point{};
        bool previousOverride = this->settings->keepRadioEnabled();
        while (!stopToken.stop_requested())
        {
            const bool override = this->settings->keepRadioEnabled();
            if (previousOverride && !override)
                graceUntil = std::chrono::steady_clock::now() + std::chrono::seconds(1);
            if (override)
                graceUntil = {};
            previousOverride = override;
            const bool switchEnabled = override || std::chrono::steady_clock::now() < graceUntil ||
                                       platform::isRadioSwitchEnabled();
            if (switchEnabled && !radioEnabled)
            {
                platform::enableRadio();
                radioEnabled = true;
            }
            else if (!switchEnabled && radioEnabled)
            {
                platform::disableRadio();
                radioEnabled = false;
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    
        platform::disableRadio();
        radioEnabled = false; });
}