#include <cassert>
#include <chrono>
#include <fstream>

#include "control/LogService.h"

int main() {
    const auto path = std::filesystem::temp_directory_path() /
                      ("goatvision-log-test-" +
                       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    {
        std::ofstream output(path, std::ios::binary);
        for (int i = 0; i < 205; ++i)
            output << "line " << i << "\n";
    }
    LogService logs(path);
    const auto latest = logs.page({{"id", "1"}});
    assert(latest["type"] == 5 && latest["id"] == "1" && !latest.contains("requestId"));
    assert(latest["lines"].size() == 100 && latest["lines"][0] == "line 105" &&
           latest["lines"][99] == "line 204" && latest["totalPages"] == 3 &&
           latest["hasMore"] == true);
    const auto middle = logs.page({{"id", "2"},
                                   {"cursor", latest["cursor"]},
                                   {"end", latest["end"]},
                                   {"generation", latest["generation"]}});
    assert(middle["lines"].size() == 100 && middle["lines"][0] == "line 5" &&
           middle["lines"][99] == "line 104");
    const auto oldest = logs.page({{"id", "3"},
                                   {"cursor", middle["cursor"]},
                                   {"end", latest["end"]},
                                   {"generation", latest["generation"]}});
    assert(oldest["lines"].size() == 5 && oldest["lines"][0] == "line 0" &&
           oldest["lines"][4] == "line 4" && oldest["hasMore"] == false);
    const auto cursor = latest["end"].get<uint64_t>();
    {
        std::ofstream output(path, std::ios::binary | std::ios::app);
        output << "partial";
    }
    auto live = logs.live(latest["generation"], cursor);
    assert(live["type"] == 6);
    assert(live["lines"].empty() && live["cursor"] == cursor);
    {
        std::ofstream output(path, std::ios::binary | std::ios::app);
        output << " line\nnext\n";
    }
    live = logs.live(latest["generation"], cursor);
    assert(live["lines"].size() == 2 && live["lines"][0] == "partial line" &&
           live["lines"][1] == "next");
    const auto advanced = live["cursor"].get<uint64_t>();
    assert(advanced > cursor);
    for (int i = 0; i < 3; ++i) {
        const auto repeated = logs.live(latest["generation"], advanced);
        assert(repeated["lines"].empty() && repeated["cursor"] == advanced &&
               repeated["reset"] == false);
    }
    {
        std::ofstream output(path, std::ios::binary | std::ios::app);
        output << "unfinished";
    }
    const auto beforeComplete = logs.page({{"id", "4"}});
    assert(beforeComplete["end"] == advanced);
    assert(beforeComplete["lines"].front() == "line 107" &&
           beforeComplete["lines"].back() == "next");
    assert(logs.live(latest["generation"], advanced)["lines"].empty());
    {
        std::ofstream output(path, std::ios::binary | std::ios::app);
        output << " complete\n";
    }
    const auto completed = logs.live(latest["generation"], advanced);
    assert(completed["lines"].size() == 1 && completed["lines"][0] == "unfinished complete");
    assert(logs.live(latest["generation"], completed["cursor"].get<uint64_t>())["lines"].empty());
    assert(logs.live("wrong", cursor)["reset"] == true);
    std::filesystem::remove(path);
}
