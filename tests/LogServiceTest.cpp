#include "control/LogService.h"

#include <cassert>
#include <chrono>
#include <fstream>

int main()
{
    const auto path = std::filesystem::temp_directory_path() /
        ("goatvision-log-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    {
        std::ofstream output(path, std::ios::binary);
        for (int i = 0; i < 205; ++i)
            output << "line " << i << "\n";
    }
    LogService logs(path);
    const auto latest = logs.page({{"requestId", "1"}});
    assert(latest["lines"].size() == 100 && latest["lines"][0] == "line 105" &&
           latest["lines"][99] == "line 204" && latest["totalPages"] == 3 && latest["hasMore"] == true);
    const auto middle = logs.page({{"requestId", "2"}, {"cursor", latest["cursor"]},
        {"end", latest["end"]}, {"generation", latest["generation"]}});
    assert(middle["lines"].size() == 100 && middle["lines"][0] == "line 5" &&
           middle["lines"][99] == "line 104");
    const auto oldest = logs.page({{"requestId", "3"}, {"cursor", middle["cursor"]},
        {"end", latest["end"]}, {"generation", latest["generation"]}});
    assert(oldest["lines"].size() == 5 && oldest["lines"][0] == "line 0" &&
           oldest["lines"][4] == "line 4" && oldest["hasMore"] == false);
    const auto cursor = latest["end"].get<uint64_t>();
    {
        std::ofstream output(path, std::ios::binary | std::ios::app);
        output << "partial";
    }
    auto live = logs.live(latest["generation"], cursor);
    assert(live["lines"].empty() && live["cursor"] == cursor);
    {
        std::ofstream output(path, std::ios::binary | std::ios::app);
        output << " line\nnext\n";
    }
    live = logs.live(latest["generation"], cursor);
    assert(live["lines"].size() == 2 && live["lines"][0] == "partial line" && live["lines"][1] == "next");
    assert(logs.live("wrong", cursor)["reset"] == true);
    std::filesystem::remove(path);
}
