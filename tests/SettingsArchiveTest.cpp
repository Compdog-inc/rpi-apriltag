#include <cassert>

#include "control/SettingsArchive.h"

int main() {
    const nlohmann::json files{{"global.json", {{"keepRadioEnabled", false}}},
                               {"global.json", {{"robotSerialPort", "COM3"}}}};
    const auto archive = settings_archive::pack(files);
    assert(archive.size() > 22 && archive[0] == 'P' && archive[1] == 'K');
    assert(settings_archive::unpack(archive) == files);
    try {
        settings_archive::unpack({1, 2, 3});
        assert(false);
    } catch (const std::exception&) {
    }
    try {
        settings_archive::unpack(settings_archive::pack({{"other.json", {}}}));
        assert(false);
    } catch (const std::exception&) {
    }
}
