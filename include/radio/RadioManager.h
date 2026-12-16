#pragma once

#include <thread>

class RadioManager
{
public:
    RadioManager();
    bool isRadioEnabled() const { return radioEnabled; }

private:
    bool radioEnabled;
    std::jthread radioThread;
};