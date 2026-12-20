#include <atomic>
#include <chrono>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <thread>
#include <utility>
#include <vector>

#include "control/CameraPreferences.h"
#include "control/DeviceController.h"
#include "control/DeviceWebSocket.h"
#include "control/RealtimeTelemetryPublisher.h"
#include "control/ShutdownSignal.h"
#include "device/utils.h"
#include "logger.h"
#include "mjpeg/MJPEGWriter.h"
#include "radio/RadioManager.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif

using namespace std::chrono_literals;

int run()
{
    Logger::init();
    auto globalSettings = std::make_shared<GlobalSettings>(
        camera_preferences::settingsPath().parent_path() / "global.json");
    RadioManager radioManager(globalSettings);
    auto logger = Logger::get("Main");

    const std::filesystem::path webRoot = executable_directory().parent_path() / "web";
    if (!std::filesystem::exists(webRoot))
    {
        logger->error("Web root directory does not exist: {}", webRoot.string());
        return -1;
    }

    constexpr int websocketPort = 5800;
    constexpr int streamPort = 5801;
    const std::filesystem::path configFile = camera_preferences::settingsPath();
    CameraPreferencesMap preferences;
    camera_preferences::load(configFile, preferences);
    const auto processStarted = std::chrono::steady_clock::now();

    MJPEGWriter stream(streamPort);
    stream.start();
    if (!stream.isOpened())
        logger->error("Unable to start the camera stream listener on port {}", streamPort);

    DeviceWebSocket webSocket(webRoot, websocketPort);
    RealtimeTelemetryPublisher realtimeTelemetry(webSocket);
    DeviceController controller(std::move(preferences), configFile, stream,
                                webSocket, realtimeTelemetry, processStarted, globalSettings);
    controller.start();
    webSocket.publish(controller.snapshot());

    std::atomic_bool webServerRunning{true};
    std::jthread webServerThread([&webSocket, &webServerRunning](std::stop_token stopToken)
                                 {
                                     webSocket.run(stopToken);
                                     webServerRunning = false; });

    auto nextDiscovery = std::chrono::steady_clock::now();
    auto lastStatePublish = nextDiscovery;
    std::string maintenanceAction;
    while (maintenanceAction.empty() && !ShutdownSignal::stopRequested())
    {
        const auto now = std::chrono::steady_clock::now();
        if (now >= nextDiscovery)
        {
            nextDiscovery = now + 1s;
            controller.discoverCameras();
        }

        maintenanceAction = controller.processCommands(webServerRunning);
        if (now - lastStatePublish >= 1s)
        {
            webSocket.publish(controller.snapshot());
            lastStatePublish = now;
        }
        std::this_thread::sleep_for(5ms);
    }

    realtimeTelemetry.stop();
    webServerThread.request_stop();
    webServerThread.join();
    controller.stop();
    stream.stop();
    return ShutdownSignal::stopRequested() || maintenanceAction.empty()
               ? 0
               : (maintenanceAction == "restartSoftware" ? 1 : 2);
}

int main(int argc, char *argv[])
{
    (void)argc;
#ifdef _WIN32
    (void)argv;
#endif
    if (!ShutdownSignal::install())
    {
        std::fputs("Unable to install shutdown signal handlers\n", stderr);
        return 1;
    }
    const int action = run();
    if (action < 0)
        return 1;

    auto logger = Logger::get("Main");

#ifdef _WIN32
    if (action == 1)
    {
        std::vector<wchar_t> executable(32768);
        const DWORD length = GetModuleFileNameW(nullptr, executable.data(), static_cast<DWORD>(executable.size()));
        if (length == 0 || length >= executable.size())
        {
            logger->error("Unable to determine executable path: {}", GetLastError());
            return 1;
        }
        std::wstring commandLine = GetCommandLineW();
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION process{};
        if (!CreateProcessW(executable.data(), commandLine.data(), nullptr, nullptr, FALSE, 0,
                            nullptr, nullptr, &startup, &process))
        {
            logger->error("Unable to restart software: {}", GetLastError());
            return 1;
        }
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
#else
    if (action == 1)
        execv("/proc/self/exe", argv);
    else if (action == 2)
        execl("/sbin/reboot", "reboot", static_cast<char *>(nullptr));
    if (action != 0)
    {
        logger->error("Unable to execute maintenance action: {}", std::strerror(errno));
        return 1;
    }
#endif
    return 0;
}
