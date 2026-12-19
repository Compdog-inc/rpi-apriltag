#include "device/CameraFrameGrabber.h"

#include <algorithm>

void CameraFrameGrabber::reset()
{
    std::lock_guard lock(mutex);
    stopping = failed = done = false;
    latest = delivered = 0;
    timestamp = {};
}

void CameraFrameGrabber::run(const Grab &grab)
{
    struct Completion
    {
        CameraFrameGrabber &owner;
        ~Completion()
        {
            std::lock_guard lock(owner.mutex);
            owner.done = true;
            owner.finished.notify_all();
        }
    } completion{*this};
    for (;;)
    {
        {
            std::lock_guard lock(mutex);
            if (stopping)
                return;
        }
        bool success = false;
        {
            std::lock_guard lock(captureMutex);
            {
                std::lock_guard state(mutex);
                if (stopping)
                    return;
            }
            success = grab();
        }
        {
            std::lock_guard lock(mutex);
            if (stopping)
                return;
            if (!success)
            {
                failed = true;
                changed.notify_all();
                return;
            }
            timestamp = Clock::now();
            ++latest;
        }
        changed.notify_all();
    }
}

std::optional<CameraFrame> CameraFrameGrabber::getNewFrame(
    std::chrono::milliseconds timeout, const Retrieve &retrieve)
{
    const auto deadline = Clock::now() + timeout;
    std::unique_lock lock(mutex);
    if (!changed.wait_until(lock, deadline, [&] { return stopping || failed || latest != delivered; }) ||
        stopping || failed)
        return std::nullopt;
    lock.unlock();

    std::unique_lock capture(captureMutex, std::defer_lock);
    const auto captureDeadline = std::max(deadline, Clock::now() + std::chrono::milliseconds(100));
    if (!capture.try_lock_until(captureDeadline))
        return std::nullopt;
    lock.lock();
    if (stopping || failed || latest == delivered)
        return std::nullopt;
    const auto sequence = latest;
    const auto captureTime = timestamp;
    if (!retrieve())
    {
        failed = true;
        changed.notify_all();
        return std::nullopt;
    }
    delivered = sequence;
    return CameraFrame{delivered, captureTime};
}

bool CameraFrameGrabber::stop(std::thread &worker)
{
    if (!worker.joinable())
        return true;
    {
        std::lock_guard lock(mutex);
        stopping = true;
    }
    changed.notify_all();
    std::unique_lock lock(mutex);
    if (finished.wait_for(lock, std::chrono::milliseconds(500), [&] { return done; }))
    {
        lock.unlock();
        worker.join();
        return true;
    }
    // A backend may be stuck in its own blocking capture call; never hold process shutdown for it.
    worker.detach();
    return false;
}
