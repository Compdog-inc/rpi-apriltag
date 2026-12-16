#include "radio/RadioManager.h"
#include "device/platform.h"

RadioManager::RadioManager()
    : radioEnabled(false)
{
    platform::setupAccessPoint();
    platform::disableRadio();

    radioThread = std::jthread([this](std::stop_token stopToken)
                               {
        while (!stopToken.stop_requested())
        {
            bool switchEnabled = platform::isRadioSwitchEnabled();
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