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
        while (!stopToken.stop_requested())
        {
            const bool switchEnabled = this->settings->keepRadioEnabled() || platform::isRadioSwitchEnabled();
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