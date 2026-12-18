#include "device/platform.h"

#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include <fmt/format.h>
#include <wiringPi.h>

#include "logger.h"

using namespace std::string_literals;

extern char **environ;

// Orange Pi Zero 2W GPIO pin for the radio switch
// GPIO 37 (wPi 25)
constexpr int RADIO_SWITCH_GPIO_PIN = 25; // wPi number

static std::string ssid;

namespace platform
{
    std::string getName()
    {
        return "Orange Pi Zero 2W";
    }

    std::vector<CameraDevice> getAvailableCameras()
    {
        return {
            {
                .name = "OV9281 Camera",
                .path = "/dev/video0",

                .supportedModes = {
                    {
                        .format = CameraFormat::MJPEG,
                        .encoding = CameraEncoding::GRAY,
                        .width = 640,
                        .height = 480,
                        .framerate = 120,
                    },
                    {
                        .format = CameraFormat::MJPEG,
                        .encoding = CameraEncoding::GRAY,
                        .width = 640,
                        .height = 480,
                        .framerate = 100,
                    },
                },
                .autoExposureControl = "auto_exposure",
                .exposureControl = "exposure_time_absolute",
                .backlightCompensationControl = "backlight_compensation",
                .brightnessControl = "brightness",
                .gainControl = "gain",
            },
        };
    }

    static std::string cameraFormatToString(CameraFormat format)
    {
        switch (format)
        {
        case CameraFormat::MJPEG:
            return "MJPEG";
        case CameraFormat::YUYV:
            return "YUYV";
        case CameraFormat::GRAY8:
            return "GRAY8";
        default:
            throw std::runtime_error("Unsupported camera format");
        }
    }

    static std::string cameraEncodingToString(CameraEncoding encoding)
    {
        switch (encoding)
        {
        case CameraEncoding::GRAY:
            return "GRAY8";
        case CameraEncoding::BGR:
            return "BGR";
        default:
            throw std::runtime_error("Unsupported camera encoding");
        }
    }

    cv::VideoCapture createVideoCapture(const CameraSettings &settings)
    {
        auto logger = Logger::get("Platform");
        logger->trace("Creating VideoCapture for camera '{}' ({}) with settings: modeIndex={}, autoExposure={}, exposure={}, backlightCompensation={}, brightness={}, gain={}",
                      settings.device.name, settings.device.path,
                      settings.modeIndex, settings.autoExposure, settings.exposure,
                      static_cast<uint8_t>(settings.backlightCompensation), settings.brightness, settings.gain);

        // Device settings
        std::string pipeline = fmt::format("v4l2src device={} "
                                           "extra-controls=s,{}={},{}={},{}={},{}={},{}={} ! "
                                           "{},width={},height={},framerate={}/1 ! ",
                                           settings.device.path,
                                           settings.device.autoExposureControl, settings.autoExposure ? 2 : 1,
                                           settings.device.exposureControl, settings.exposure,
                                           settings.device.backlightCompensationControl, static_cast<uint8_t>(settings.backlightCompensation),
                                           settings.device.brightnessControl, settings.brightness,
                                           settings.device.gainControl, settings.gain,
                                           settings.getMode().format == CameraFormat::MJPEG ? "image/jpeg" : fmt::format("video/x-raw,format={}", cameraFormatToString(settings.getMode().format)),
                                           settings.getMode().width, settings.getMode().height, settings.getMode().framerate);

        // Decoding pipeline
        switch (settings.getMode().format)
        {
        case CameraFormat::MJPEG:
            pipeline +=
                fmt::format(
                    "jpegdec ! "
                    "videoconvert ! "
                    "video/x-raw,format={} ! ",
                    cameraEncodingToString(settings.getMode().encoding));
            break;
        case CameraFormat::YUYV:
            pipeline +=
                fmt::format(
                    "videoconvert ! "
                    "video/x-raw,format={} ! ",
                    cameraEncodingToString(settings.getMode().encoding));
            break;
        case CameraFormat::GRAY8:
            // No additional decoding needed for GRAY8 format
            break;
        default:
            throw std::runtime_error("Unsupported camera format");
        }

        // Sink settings
        pipeline += "appsink max-buffers=1 drop=true sync=false"s;

        logger->trace("Opening GStreamer pipeline: {}", pipeline);

        return cv::VideoCapture(pipeline, cv::CAP_GSTREAMER);
    }

    bool isRadioSwitchEnabled()
    {
        return digitalRead(RADIO_SWITCH_GPIO_PIN) == LOW;
    }

    std::string getMacAddress(const std::string &interface)
    {
        std::ifstream file("/sys/class/net/" + interface + "/address");

        std::string mac;
        if (file.is_open())
        {
            std::getline(file, mac);
        }

        file.close();

        if (mac.length() != 17)
        {
            throw std::runtime_error(fmt::format("Invalid MAC address for interface {}: {}", interface, mac));
        }

        return mac;
    }

    bool runCreateAp(const std::vector<std::string> &args, const std::shared_ptr<spdlog::logger> &logger)
    {
        std::vector<char *> argv;
        argv.reserve(args.size() + 1);
        for (auto &arg : args)
        {
            argv.push_back(arg.data());
        }
        argv.push_back(nullptr);

        pid_t pid = -1;
        int rc = ::posix_spawn(&pid, "/usr/bin/create_ap", nullptr, nullptr, argv.data(), environ);
        if (rc != 0)
        {
            logger->error("Failed to spawn create_ap: {}", std::strerror(rc));
            return false;
        }

        logger->trace("Started create_ap with PID {}", pid);

        int status = 0;
        while (::waitpid(pid, &status, 0) < 0)
        {
            if (errno != EINTR)
            {
                logger->error("waitpid() failed for create_ap: {}", std::strerror(errno));
                return false;
            }
        }

        return true;
    }

    void setupAccessPoint()
    {
        auto logger = Logger::get("Platform");

        std::string macAddress;
        try
        {
            macAddress = getMacAddress("wlan0");
        }
        catch (const std::exception &e)
        {
            logger->error("Failed to get MAC address: {}", e.what());
            logger->critical("Could not initialize access point!");
            return;
        }

        logger->trace("MAC address of wlan0: {}", macAddress);

        ssid = fmt::format(
            "GoatVision-{}",
            macAddress.substr(9, 2) +
                macAddress.substr(12, 2) +
                macAddress.substr(15, 2));

        logger->info("Setting up access point with SSID: {}", ssid);

        // setup kill switch gpio
        if (wiringPiSetup() == -1)
        {
            logger->error("WiringOP initialization failed");
            return;
        }

        logger->info("WiringOP initialized successfully");

        logger->trace("Setting up GPIO pin {} for radio switch", RADIO_SWITCH_GPIO_PIN);
        pinMode(RADIO_SWITCH_GPIO_PIN, INPUT);
        pullUpDnControl(RADIO_SWITCH_GPIO_PIN, PUD_UP);
        logger->info("GPIO pin {} set up for radio switch", RADIO_SWITCH_GPIO_PIN);
    }

    bool runRfkill(const char *action, const std::shared_ptr<spdlog::logger> &logger)
    {
        const char *path = "/usr/sbin/rfkill";
        char *const argv[] = {
            const_cast<char *>("rfkill"),
            const_cast<char *>(action),
            const_cast<char *>("all"),
            nullptr};

        pid_t pid = -1;
        int rc = ::posix_spawn(&pid, path, nullptr, nullptr, argv, environ);
        if (rc != 0)
        {
            logger->error("posix_spawn() failed for rfkill {}: {}", action, std::strerror(rc));
            return false;
        }

        int status = 0;
        while (::waitpid(pid, &status, 0) < 0)
        {
            if (errno != EINTR)
            {
                logger->error("waitpid() failed for rfkill {}: {}", action, std::strerror(errno));
                return false;
            }
        }

        if (WIFEXITED(status) && WEXITSTATUS(status) == 0)
        {
            return true;
        }

        if (WIFEXITED(status))
        {
            logger->error("rfkill {} all exited with code {}", action, WEXITSTATUS(status));
        }
        else if (WIFSIGNALED(status))
        {
            logger->error("rfkill {} all killed by signal {}", action, WTERMSIG(status));
        }
        else
        {
            logger->error("rfkill {} all failed (status={})", action, status);
        }
        return false;
    }

    void enableRadio()
    {
        auto logger = Logger::get("Platform");
        logger->info("Enabling radio");
        if (runRfkill("unblock", logger))
        {
            logger->info("Radio enabled");
        }

        std::vector<std::string> args = {
            "create_ap",
            "--no-virt",
            "-w", "2",
            "-c", "44",
            "--redirect-to-localhost",
            "--country", "US",
            "--freq-band", "5",
            "--daemon",
            "-n",
            "wlan0",
            ssid,
            "goatvision"};

        runCreateAp(args, logger);

        logger->info("Access point enabled");
    }

    void disableRadio()
    {
        auto logger = Logger::get("Platform");
        logger->info("Disabling radio");
        if (runRfkill("block", logger))
        {
            logger->info("Radio disabled");
        }

        std::vector<std::string> args = {
            "create_ap",
            "--stop",
            "wlan0"};

        runCreateAp(args, logger);

        logger->info("Access point disabled");
    }
}