#include <cassert>
#include <chrono>
#include <fstream>
#include <thread>

#include "control/GlobalSettings.h"
#include "logger.h"

namespace Logger {
    std::shared_ptr<spdlog::logger> get(const std::string&) {
        return spdlog::default_logger();
    }
}  // namespace Logger

int main() {
    const auto path =
        std::filesystem::temp_directory_path() /
        ("goatvision-global-test-" +
         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())) /
        "global.json";
    GlobalSettings settings(path);
    assert(settings.keepRadioEnabled());
    assert(settings.fieldLayout() == "Override 2027");
    settings.setFieldLayout("Override 2027");
    settings.setKeepRadioEnabled(false);
    const std::string port =
#ifdef _WIN32
        "COM3";
#else
        "/dev/ttyUSB0";
#endif
    settings.setRobotSerialPort(port);
    assert(!settings.keepRadioEnabled() && !std::filesystem::exists(path));
    settings.flushIfDue();
    assert(!std::filesystem::exists(path));
    std::this_thread::sleep_for(std::chrono::milliseconds(1050));
    settings.flushIfDue();
    assert(std::filesystem::exists(path));
    GlobalSettings restarted(path);
    assert(!restarted.keepRadioEnabled());
    assert(restarted.robotSerialPort() == port);
    restarted.setKeepRadioEnabled(true);
    restarted.flush();
    assert(GlobalSettings(path).keepRadioEnabled());
    assert(GlobalSettings(path).robotSerialPort() == port);
    restarted.reset();
    assert(restarted.keepRadioEnabled() && !std::filesystem::exists(path));
    assert(restarted.robotSerialPort().empty());
    std::filesystem::remove(path.parent_path());
}
