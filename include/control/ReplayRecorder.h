#pragma once

#include <chrono>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <nlohmann/json.hpp>
#include <opencv2/core.hpp>
#include <string>
#include <unordered_map>
#include <vector>

class ReplayRecorder {
public:
    static constexpr size_t defaultMemoryMb = 512;
    static constexpr size_t chunkSize = 64 * 1024;
    using StateProvider = std::function<nlohmann::json()>;

    explicit ReplayRecorder(std::filesystem::path directory, std::filesystem::path logPath = {});
    void setMemoryLimitMb(size_t megabytes);
    void setStateProvider(StateProvider provider);
    void activate(const std::string& id);
    void deactivate(const std::string& id);
    void frame(const std::string& id, const cv::Mat& image, double time,
               const nlohmann::json& state);
    nlohmann::json record(double seconds);
    nlohmann::json list() const;
    nlohmann::json get(const std::string& name) const;
    void remove(const std::string& name) const;
    std::vector<uint8_t> read(const std::string& name) const;

private:
    struct Frame {
        std::vector<uint8_t> jpeg;
        std::vector<uint8_t> state;
        double time;
        int width;
        int height;
        size_t size;
    };
    struct Camera {
        std::deque<std::shared_ptr<Frame>> frames;
        size_t bytes = 0;
        uint64_t index = 0;
    };
    std::filesystem::path directory;
    std::filesystem::path logPath;
    mutable std::mutex mutex;
    std::mutex archiveMutex;
    std::unordered_map<std::string, Camera> cameras;
    size_t memoryLimit = defaultMemoryMb * 1024 * 1024;
    StateProvider stateProvider;
    std::filesystem::path archivePath(const std::string& name) const;
    void trim(Camera& camera);
};

namespace replay_format {
    cv::Size resolution(int width, int height);
    std::vector<uint8_t> jpeg(const cv::Mat& image, cv::Size size);
    std::vector<uint8_t> avi(const std::vector<std::vector<uint8_t>>& frames, int width, int height,
                             int fps);
    std::vector<uint8_t> gzip(const std::vector<uint8_t>& bytes);
}  // namespace replay_format
