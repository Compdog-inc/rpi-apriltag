#include <miniz.h>

#include <algorithm>
#include <cassert>
#include <chrono>
#include <fstream>
#include <opencv2/imgcodecs.hpp>
#include <sstream>
#include <string>

#include "control/ReplayRecorder.h"

namespace {
    std::vector<uint8_t> entry(const std::vector<uint8_t>& bytes, const std::string& name) {
        mz_zip_archive zip{};
        assert(mz_zip_reader_init_mem(&zip, bytes.data(), bytes.size(), 0));
        size_t size = 0;
        auto* data =
            static_cast<uint8_t*>(mz_zip_reader_extract_file_to_heap(&zip, name.c_str(), &size, 0));
        assert(data);
        std::vector<uint8_t> result(data, data + size);
        mz_free(data);
        mz_zip_reader_end(&zip);
        return result;
    }
    std::string text(const std::vector<uint8_t>& data, size_t pos) {
        return {data.begin() + pos, data.begin() + pos + 4};
    }
    uint32_t number(const std::vector<uint8_t>& data, size_t pos) {
        return static_cast<uint32_t>(data[pos]) | (static_cast<uint32_t>(data[pos + 1]) << 8) |
               (static_cast<uint32_t>(data[pos + 2]) << 16) |
               (static_cast<uint32_t>(data[pos + 3]) << 24);
    }
}  // namespace

int main() {
    const auto root = std::filesystem::temp_directory_path() /
                      ("goatvision-replay-test-" +
                       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto log = root / "goatvision.log";
    std::filesystem::create_directories(root);
    {
        std::ofstream output(log, std::ios::binary);
        output << "replay log\n";
    }
    ReplayRecorder recorder(root / "replay", log);
    recorder.setStateProvider(
        [] { return nlohmann::json{{"deviceInfo", {{"name", "Goat Vision"}}}}; });
    assert(replay_format::resolution(1920, 1080) == cv::Size(512, 288));
    assert(replay_format::resolution(480, 640) == cv::Size(240, 320));
    assert(replay_format::resolution(100, 100) == cv::Size(320, 320));
    recorder.activate("cam");
    recorder.activate("empty");
    recorder.activate("other");
    recorder.frame("other", cv::Mat(480, 640, CV_8UC3), 4,
                   {{"camera", {{"id", "other"}, {"active", true}}}, {"rawRobotPose", {{"x", 9}}}});
    recorder.frame("inactive", cv::Mat(480, 640, CV_8UC3), 1, {});
    for (int i = 0; i < 5; ++i) {
        recorder.frame("cam", cv::Mat(480, 640, CV_8UC3, cv::Scalar(i * 40, 50, 100)), i,
                       {{"camera", {{"id", "cam"}, {"active", true}}},
                        {"targets", nlohmann::json::array()},
                        {"fieldLayout", {{"name", "field"}}},
                        {"robotPose",
                         {{"x", 1},
                          {"y", 2},
                          {"z", 0},
                          {"roll", 0},
                          {"pitch", 0},
                          {"yaw", 0},
                          {"usedTags", nlohmann::json::array()}}},
                        {"rawRobotPose", {{"x", 3}}}});
    }
    auto first = recorder.record(2);
    auto second = recorder.record(2);
    assert(first.at("name") != second.at("name"));
    assert(first.at("name").get<std::string>().ends_with(".replay"));
    assert(recorder.list().size() == 2);
    auto bytes = recorder.read(first.at("name").get<std::string>());
    auto states = entry(bytes, "cam.msgpackl");
    std::istringstream stream(std::string(states.begin(), states.end()));
    auto frame = nlohmann::json::from_msgpack(stream, false);
    assert(frame.at("frameIndex") == 0);
    assert(frame.at("time") == 2);
    assert(frame.at("camera").at("id") == "cam");
    assert(frame.at("camera").at("active") == true);
    assert(frame.at("device").at("deviceInfo").at("name") == "Goat Vision");
    assert(frame.at("fieldLayout").at("name") == "field");
    assert(frame.at("robotPose").at("pose").at("x") == 1);
    assert(frame.at("rawRobotPose").at("x") == 3);
    auto other = entry(bytes, "other.msgpackl");
    auto otherFrame = nlohmann::json::from_msgpack(other);
    assert(otherFrame.at("camera").at("id") == "other");
    assert(otherFrame.at("rawRobotPose").at("x") == 9);
    assert(nlohmann::json::from_msgpack(stream, false).at("frameIndex") == 1);
    assert(nlohmann::json::from_msgpack(stream, false).at("frameIndex") == 2);
    auto avi = entry(bytes, "cam.avi");
    assert(text(avi, 0) == "RIFF" && text(avi, 8) == "AVI ");
    assert(text(avi, 12) == "LIST" && text(avi, 20) == "hdrl");
    assert(number(avi, 4) + 8 == avi.size());
    size_t movi = 0, idx = 0;
    for (size_t pos = 12; pos + 8 <= avi.size();
         pos += 8 + number(avi, pos + 4) + (number(avi, pos + 4) & 1)) {
        if (text(avi, pos) == "LIST" && text(avi, pos + 8) == "movi") movi = pos + 8;
        if (text(avi, pos) == "idx1") idx = pos;
    }
    assert(movi && idx && number(avi, idx + 4) == 48);
    for (size_t i = 0; i < 3; ++i) {
        const auto index = idx + 8 + 16 * i;
        assert(text(avi, index) == "00dc");
        const auto framePos = movi + number(avi, index + 8);
        assert(text(avi, framePos) == "00dc");
        const auto frameSize = number(avi, index + 12);
        assert(frameSize == number(avi, framePos + 4));
        assert(avi[framePos + 8] == 0xff && avi[framePos + 9] == 0xd8);
        assert(avi[framePos + 8 + frameSize - 2] == 0xff &&
               avi[framePos + 8 + frameSize - 1] == 0xd9);
    }
    assert(entry(bytes, "empty.msgpackl").empty());
    assert(text(entry(bytes, "empty.avi"), 0) == "RIFF");
    auto compressed = entry(bytes, "goatvision.log.gz");
    assert(compressed[0] == 0x1f && compressed[1] == 0x8b);
    assert(compressed[2] == 8);
    size_t decodedSize = 0;
    auto* decoded = static_cast<uint8_t*>(tinfl_decompress_mem_to_heap(
        compressed.data() + 10, compressed.size() - 18, &decodedSize, 0));
    assert(decoded && std::string(decoded, decoded + decodedSize) == "replay log\n");
    mz_free(decoded);
    recorder.remove(first.at("name").get<std::string>());
    assert(recorder.list().size() == 1);
    recorder.deactivate("cam");
    recorder.frame("cam", cv::Mat(480, 640, CV_8UC3), 10, {});
    recorder.activate("cam");
    assert(entry(recorder.read(recorder.record(2).at("name").get<std::string>()), "cam.msgpackl")
               .empty());
    ReplayRecorder capped(root / "capped");
    capped.setMemoryLimitMb(1);
    capped.activate("cam");
    for (int i = 0; i < 80; ++i) {
        cv::Mat noise(320, 512, CV_8UC3);
        cv::randu(noise, cv::Scalar(0, 0, 0), cv::Scalar(255, 255, 255));
        capped.frame("cam", noise, i, {});
    }
    const auto cappedBytes = capped.read(capped.record(1000).at("name").get<std::string>());
    auto cappedStates = entry(cappedBytes, "cam.msgpackl");
    std::istringstream cappedStream(std::string(cappedStates.begin(), cappedStates.end()));
    size_t count = 0;
    while (cappedStream.peek() != std::char_traits<char>::eof()) {
        auto frame = nlohmann::json::from_msgpack(cappedStream, false);
        assert(frame.at("frameIndex") == count);
        ++count;
    }
    assert(count > 0 && count < 80);
    ReplayRecorder stateCapped(root / "state-capped");
    stateCapped.setMemoryLimitMb(1);
    stateCapped.activate("cam");
    const std::string largeState(400000, 'x');
    for (int i = 0; i < 3; ++i)
        stateCapped.frame("cam", cv::Mat(8, 8, CV_8UC3, cv::Scalar(0, 0, 0)), i,
                          {{"payload", largeState}});
    const auto stateArchive =
        stateCapped.read(stateCapped.record(1000).at("name").get<std::string>());
    const auto stateBytes = entry(stateArchive, "cam.msgpackl");
    std::istringstream stateStream(std::string(stateBytes.begin(), stateBytes.end()));
    size_t stateCount = 0;
    while (stateStream.peek() != std::char_traits<char>::eof()) {
        const auto frame = nlohmann::json::from_msgpack(stateStream, false);
        assert(frame.at("time") == stateCount + 1);
        assert(frame.at("payload") == largeState);
        ++stateCount;
    }
    assert(stateCount == 2);
    std::filesystem::remove_all(root);
}
