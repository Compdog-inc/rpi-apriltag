#include "device/CameraFrameGrabber.h"

#include <algorithm>

void CameraFrameGrabber::reset() {
    std::lock_guard lock(mutex);
    stopping = failed = done = false;
    waiting = false;
    latest = delivered = 0;
    timestamp = {};
    grabMs = 0.0;
}

void CameraFrameGrabber::run(const Grab& grab) {
    struct Completion {
        CameraFrameGrabber& owner;
        ~Completion() {
            std::lock_guard lock(owner.mutex);
            owner.done = true;
            owner.finished.notify_all();
        }
    } completion{*this};
    for (;;) {
        {
            std::lock_guard lock(mutex);
            if (stopping) return;
        }
        bool success = false;
        double elapsed = 0.0;
        {
            std::lock_guard lock(captureMutex);
            {
                std::lock_guard state(mutex);
                if (stopping) return;
            }
            const auto start = Clock::now();
            success = grab();
            elapsed = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        }
        {
            std::lock_guard lock(mutex);
            if (stopping) return;
            if (!success) {
                failed = true;
                changed.notify_all();
                handoff.notify_all();
                return;
            }
            timestamp = Clock::now();
            grabMs = elapsed;
            ++latest;
        }
        changed.notify_all();
        std::unique_lock lock(mutex);
        if (waiting && latest != delivered)
            handoff.wait_for(lock, std::chrono::milliseconds(10),
                             [&] { return stopping || !waiting || delivered == latest; });
    }
}

std::optional<CameraFrame> CameraFrameGrabber::getNewFrame(std::chrono::milliseconds timeout,
                                                           const Retrieve& retrieve) {
    const auto deadline = Clock::now() + timeout;
    std::unique_lock lock(mutex);
    waiting = true;
    handoff.notify_all();
    if (!changed.wait_until(lock, deadline,
                            [&] { return stopping || failed || latest != delivered; }) ||
        stopping || failed) {
        waiting = false;
        handoff.notify_all();
        return std::nullopt;
    }
    lock.unlock();

    std::unique_lock capture(captureMutex, std::defer_lock);
    const auto captureDeadline = std::max(deadline, Clock::now() + std::chrono::milliseconds(100));
    if (!capture.try_lock_until(captureDeadline)) {
        lock.lock();
        waiting = false;
        handoff.notify_all();
        return std::nullopt;
    }
    lock.lock();
    if (stopping || failed || latest == delivered) {
        waiting = false;
        handoff.notify_all();
        return std::nullopt;
    }
    const auto sequence = latest;
    const auto captureTime = timestamp;
    const auto elapsed = grabMs;
    if (!retrieve()) {
        failed = true;
        waiting = false;
        changed.notify_all();
        handoff.notify_all();
        return std::nullopt;
    }
    delivered = sequence;
    waiting = false;
    handoff.notify_all();
    return CameraFrame{delivered, captureTime, elapsed};
}

bool CameraFrameGrabber::stop(std::thread& worker) {
    if (!worker.joinable()) return true;
    {
        std::lock_guard lock(mutex);
        stopping = true;
    }
    changed.notify_all();
    handoff.notify_all();
    std::unique_lock lock(mutex);
    if (finished.wait_for(lock, std::chrono::milliseconds(500), [&] { return done; })) {
        lock.unlock();
        worker.join();
        return true;
    }
    // A backend may be stuck in its own blocking capture call; never hold process shutdown for it.
    worker.detach();
    return false;
}
