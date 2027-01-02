#pragma once

#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>

struct CameraFrame {
    uint64_t sequence;
    std::chrono::steady_clock::time_point timestamp;
    double grabMs = 0.0;
};

class CameraFrameGrabber {
public:
    using Clock = std::chrono::steady_clock;
    using Grab = std::function<bool()>;
    using Retrieve = std::function<bool()>;
    using Publish = std::function<void()>;

    void run(const Grab& grab, const Publish& publish = {});
    std::optional<CameraFrame> getNewFrame(std::chrono::milliseconds timeout,
                                           const Retrieve& retrieve);
    bool stop(std::thread& worker);
    void reset();

private:
    std::mutex mutex;
    std::condition_variable changed;
    std::condition_variable handoff;
    std::condition_variable finished;
    bool stopping = false;
    bool done = false;
    bool failed = false;
    bool waiting = false;
    uint64_t latest = 0;
    uint64_t delivered = 0;
    Clock::time_point timestamp{};
    double grabMs = 0.0;
};
