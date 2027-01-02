#include <atomic>
#include <chrono>
#include <cstdlib>
#include <thread>
#include <utility>

#include "control/DeviceController.h"
#include "control/DeviceWebSocket.h"
#include "control/RealtimeTelemetryPublisher.h"
#include "device/platform.h"
#include "logger.h"
#include "mjpeg/MJPEGWriter.h"

namespace Logger {
    std::shared_ptr<spdlog::logger> get(const std::string&) {
        return spdlog::default_logger();
    }
    std::filesystem::path logFilePath() {
        return {};
    }
}  // namespace Logger

namespace platform {
    std::string getName() {
        return "test";
    }
    std::vector<std::string> getAvailableSerialDevices() {
#ifdef _WIN32
        return {"COM3", "COM12"};
#else
        return {"/dev/ttyUSB0", "/dev/ttyACM0"};
#endif
    }
    SystemTelemetry getSystemTelemetry() {
        return {};
    }
    std::vector<CameraDevice> getAvailableCameras() {
        const CameraMode mode{CameraFormat::MJPEG, CameraEncoding::BGR, 640, 480, 30};
        return {
            {.name = "Camera A", .path = "test-a", .id = "a", .supportedModes = {mode}},
            {.name = "Camera B", .path = "test-b", .id = "b", .supportedModes = {mode}},
        };
    }
    cv::VideoCapture createVideoCapture(const CameraSettings&) {
        return {};
    }
    bool applyCameraSettings(cv::VideoCapture&, const CameraSettings&, const CameraSettings&) {
        return false;
    }
    bool applyAutoExposure(cv::VideoCapture&, bool, int32_t) {
        return true;
    }
}  // namespace platform

int main(int argc, char** argv) {
    if (argc != 5) return 1;
    using namespace std::chrono_literals;
    MJPEGWriter stream(std::atoi(argv[4]));
    stream.start();
    if (!stream.isOpened()) return 1;
    DeviceWebSocket webSocket(argv[3], std::atoi(argv[1]));
    RealtimeTelemetryPublisher telemetry(webSocket);
    CameraPreferencesMap preferences;
    camera_preferences::load(argv[2], preferences);
    DeviceController controller(std::move(preferences), argv[2], stream, webSocket, telemetry,
                                std::chrono::steady_clock::now());
    controller.start();
    controller.discoverCameras();
    webSocket.broadcastState(controller.snapshot());

    std::atomic_bool running{true};
    std::jthread worker([&](std::stop_token stop) {
        webSocket.run(stop);
        running = false;
    });
    DeviceMaintenanceAction action = DeviceMaintenanceAction::NONE;
    while (action == DeviceMaintenanceAction::NONE && running) {
        action = controller.processCommands(running);
        webSocket.broadcastState(controller.snapshot());
        std::this_thread::sleep_for(50ms);
    }
    std::this_thread::sleep_for(100ms);
    telemetry.stop();
    worker.request_stop();
    worker.join();
    controller.stop();
    stream.stop();
}
