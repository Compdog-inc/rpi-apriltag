#include <atomic>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

#include "device/CameraFrameGrabber.h"

using namespace std::chrono_literals;

int main() {
    {
        CameraFrameGrabber frames;
        std::mutex mutex;
        std::condition_variable published;
        int sequence = 0;
        int visible = 0;
        std::thread worker([&] {
            int pending = 0;
            frames.run(
                [&] {
                    std::this_thread::sleep_for(150ms);
                    pending = ++sequence;
                    return true;
                },
                [&] {
                    std::lock_guard lock(mutex);
                    visible = pending;
                    published.notify_all();
                });
        });
        const auto first = frames.getNewFrame(1500ms, [] { return true; });
        assert(first && first->sequence == 1 && first->grabMs >= 100);
        {
            std::unique_lock lock(mutex);
            assert(published.wait_for(lock, 1500ms, [&] { return visible == 2; }));
        }
        const auto start = std::chrono::steady_clock::now();
        const auto second = frames.getNewFrame(5ms, [] { return true; });
        assert(second && second->sequence == 2);
        assert(std::chrono::steady_clock::now() - start < 75ms);
        assert(frames.stop(worker));
    }
    {
        CameraFrameGrabber frames;
        std::atomic_int grabs{0}, retrieves{0};
        std::thread worker([&] {
            frames.run([&] {
                ++grabs;
                std::this_thread::sleep_for(20ms);
                return true;
            });
        });
        const auto first = frames.getNewFrame(1500ms, [&] {
            ++retrieves;
            return true;
        });
        assert(first && first->sequence > 0 && retrieves == 1);
        assert(first->grabMs >= 15);
        assert(!frames.getNewFrame(5ms, [&] {
            ++retrieves;
            return true;
        }));
        assert(retrieves == 1);
        const auto second = frames.getNewFrame(1500ms, [&] {
            ++retrieves;
            return true;
        });
        assert(second && second->sequence > first->sequence && retrieves == 2);
        std::this_thread::sleep_for(130ms);
        const auto latest = frames.getNewFrame(1ms, [&] {
            ++retrieves;
            return true;
        });
        assert(latest && latest->sequence > second->sequence && retrieves == 3);
        assert(frames.stop(worker));
    }
    {
        CameraFrameGrabber frames;
        std::thread worker([&] { frames.run([&] { return false; }); });
        assert(!frames.getNewFrame(1500ms, [] {
            assert(false);
            return true;
        }));
        assert(frames.stop(worker));
    }
    {
        CameraFrameGrabber frames;
        std::atomic_int grabs{0};
        std::thread worker([&] {
            frames.run([&] {
                ++grabs;
                std::this_thread::sleep_for(5ms);
                return true;
            });
        });
        const auto first = frames.getNewFrame(1500ms, [] { return true; });
        assert(first);
        for (int i = 0; i < 10; ++i) {
            std::this_thread::sleep_for(25ms);
            assert(frames.getNewFrame(1ms, [] { return true; }));
        }
        assert(grabs > 10 && frames.stop(worker));
    }
    {
        CameraFrameGrabber frames;
        std::thread worker([&] {
            frames.run([&] {
                std::this_thread::sleep_for(1200ms);
                return true;
            });
        });
        std::this_thread::sleep_for(30ms);
        assert(!frames.getNewFrame(30ms, [] { return true; }));
        const auto start = std::chrono::steady_clock::now();
        assert(!frames.stop(worker));
        assert(std::chrono::steady_clock::now() - start < 1s);
        std::this_thread::sleep_for(1250ms);
    }
}
