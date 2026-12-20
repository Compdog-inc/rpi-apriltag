#include "control/GlobalSettings.h"
#include "logger.h"

#include <cassert>
#include <chrono>
#include <fstream>

namespace Logger
{
    std::shared_ptr<spdlog::logger> get(const std::string &) { return spdlog::default_logger(); }
}

int main()
{
    const auto path = std::filesystem::temp_directory_path() /
        ("goatvision-global-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())) / "global.json";
    GlobalSettings settings(path);
    assert(settings.keepRadioEnabled());
    settings.setKeepRadioEnabled(false);
    assert(!settings.keepRadioEnabled() && std::filesystem::exists(path));
    GlobalSettings restarted(path);
    assert(!restarted.keepRadioEnabled());
    restarted.setKeepRadioEnabled(true);
    assert(GlobalSettings(path).keepRadioEnabled());
    restarted.reset();
    assert(restarted.keepRadioEnabled() && !std::filesystem::exists(path));
    std::filesystem::remove(path.parent_path());
}
