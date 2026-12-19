#include "device/platform.h"

#include <spawn.h>
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <sys/wait.h>
#include <unistd.h>

#include <fcntl.h>
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <sys/statvfs.h>

#include <algorithm>
#include <cerrno>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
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

namespace
{
    int xioctl(int descriptor, unsigned long request, void *argument)
    {
        int result;
        do
        {
            result = ioctl(descriptor, request, argument);
        } while (result == -1 && errno == EINTR);
        return result;
    }

    std::string stableCameraId(const std::string &identity)
    {
        uint64_t hash = 14695981039346656037ull;
        for (const unsigned char character : identity)
        {
            hash ^= character;
            hash *= 1099511628211ull;
        }
        std::ostringstream result;
        result << "camera-" << std::hex << hash;
        return result.str();
    }

    std::optional<CameraFormat> cameraFormatFromV4l2(uint32_t format)
    {
        if (format == V4L2_PIX_FMT_MJPEG)
            return CameraFormat::MJPEG;
        if (format == V4L2_PIX_FMT_YUYV)
            return CameraFormat::YUYV;
        if (format == V4L2_PIX_FMT_GREY)
            return CameraFormat::GRAY8;
        return std::nullopt;
    }

    void addMode(std::vector<CameraMode> &modes, CameraFormat format, uint32_t width,
                 uint32_t height, uint32_t framerate)
    {
        if (width == 0 || height == 0 || framerate == 0 ||
            width > UINT16_MAX || height > UINT16_MAX || framerate > UINT16_MAX)
            return;

        const CameraEncoding encoding = format == CameraFormat::GRAY8
                                            ? CameraEncoding::GRAY
                                            : CameraEncoding::BGR;
        const CameraMode mode{
            .format = format,
            .encoding = encoding,
            .width = static_cast<uint16_t>(width),
            .height = static_cast<uint16_t>(height),
            .framerate = static_cast<uint16_t>(framerate),
        };
        const auto existing = std::find_if(modes.begin(), modes.end(), [&](const CameraMode &candidate)
                                           { return candidate.format == mode.format &&
                                                    candidate.width == mode.width &&
                                                    candidate.height == mode.height &&
                                                    candidate.framerate == mode.framerate; });
        if (existing == modes.end())
            modes.push_back(mode);
    }

    std::vector<CameraMode> enumerateModes(int descriptor, v4l2_buf_type bufferType)
    {
        std::vector<CameraMode> modes;
        for (uint32_t formatIndex = 0; formatIndex < 64; ++formatIndex)
        {
            v4l2_fmtdesc formatDescription{};
            formatDescription.type = bufferType;
            formatDescription.index = formatIndex;
            if (xioctl(descriptor, VIDIOC_ENUM_FMT, &formatDescription) < 0)
                break;

            const auto format = cameraFormatFromV4l2(formatDescription.pixelformat);
            if (!format.has_value())
                continue;

            bool foundSize = false;
            for (uint32_t sizeIndex = 0; sizeIndex < 128; ++sizeIndex)
            {
                v4l2_frmsizeenum frameSize{};
                frameSize.index = sizeIndex;
                frameSize.pixel_format = formatDescription.pixelformat;
                if (xioctl(descriptor, VIDIOC_ENUM_FRAMESIZES, &frameSize) < 0)
                    break;

                std::vector<std::pair<uint32_t, uint32_t>> sizes;
                if (frameSize.type == V4L2_FRMSIZE_TYPE_DISCRETE)
                {
                    sizes.emplace_back(frameSize.discrete.width, frameSize.discrete.height);
                }
                else if (frameSize.type == V4L2_FRMSIZE_TYPE_STEPWISE ||
                         frameSize.type == V4L2_FRMSIZE_TYPE_CONTINUOUS)
                {
                    constexpr std::pair<uint32_t, uint32_t> commonSizes[] = {
                        {320, 240}, {640, 480}, {800, 600}, {1280, 720}, {1920, 1080}};
                    for (const auto &[width, height] : commonSizes)
                    {
                        if (width >= frameSize.stepwise.min_width && width <= frameSize.stepwise.max_width &&
                            height >= frameSize.stepwise.min_height && height <= frameSize.stepwise.max_height)
                            sizes.emplace_back(width, height);
                    }
                    break;
                }

                for (const auto &[width, height] : sizes)
                {
                    foundSize = true;
                    bool foundRate = false;
                    for (uint32_t intervalIndex = 0; intervalIndex < 64; ++intervalIndex)
                    {
                        v4l2_frmivalenum interval{};
                        interval.index = intervalIndex;
                        interval.pixel_format = formatDescription.pixelformat;
                        interval.width = width;
                        interval.height = height;
                        if (xioctl(descriptor, VIDIOC_ENUM_FRAMEINTERVALS, &interval) < 0)
                            break;

                        if (interval.type == V4L2_FRMIVAL_TYPE_DISCRETE &&
                            interval.discrete.numerator != 0)
                        {
                            const uint32_t fps = interval.discrete.denominator / interval.discrete.numerator;
                            addMode(modes, *format, width, height, fps);
                            foundRate = true;
                        }
                        else if ((interval.type == V4L2_FRMIVAL_TYPE_STEPWISE ||
                                  interval.type == V4L2_FRMIVAL_TYPE_CONTINUOUS) &&
                                 interval.stepwise.min.numerator != 0)
                        {
                            const uint32_t fps = interval.stepwise.min.denominator /
                                                 interval.stepwise.min.numerator;
                            addMode(modes, *format, width, height, fps);
                            foundRate = true;
                            break;
                        }
                    }
                    if (!foundRate)
                        addMode(modes, *format, width, height, 30);
                }

                if (frameSize.type == V4L2_FRMSIZE_TYPE_DISCRETE)
                    continue;
                break;
            }

            if (!foundSize)
                continue;
        }
        std::sort(modes.begin(), modes.end(), [](const CameraMode &left, const CameraMode &right)
                  { return std::tie(left.width, left.height, left.framerate, left.format) <
                           std::tie(right.width, right.height, right.framerate, right.format); });
        if (modes.size() > 255)
            modes.resize(255);
        return modes;
    }
}

namespace platform
{
    std::string getName()
    {
        return "Orange Pi Zero 2W";
    }

    SystemTelemetry getSystemTelemetry()
    {
        using Clock = std::chrono::steady_clock;
        static std::optional<std::pair<uint64_t, uint64_t>> previousCpuTimes;
        static std::optional<uint64_t> previousNetworkBytes;
        static Clock::time_point previousNetworkSample;

        SystemTelemetry telemetry;
        {
            std::ifstream osRelease("/etc/os-release");
            std::string line;
            while (std::getline(osRelease, line))
            {
                constexpr std::string_view key = "PRETTY_NAME=";
                if (!line.starts_with(key))
                    continue;
                telemetry.imageVersion = line.substr(key.size());
                if (telemetry.imageVersion.size() >= 2 &&
                    telemetry.imageVersion.front() == '"' &&
                    telemetry.imageVersion.back() == '"')
                    telemetry.imageVersion = telemetry.imageVersion.substr(1, telemetry.imageVersion.size() - 2);
                break;
            }
        }
        for (const char *modelPath : {"/proc/device-tree/model", "/sys/firmware/devicetree/base/model"})
        {
            std::ifstream modelFile(modelPath, std::ios::binary);
            if (modelFile)
            {
                std::getline(modelFile, telemetry.hardwareModel, '\0');
                if (!telemetry.hardwareModel.empty())
                    break;
            }
        }
        telemetry.gpuAcceleration = "CPU";

        {
            std::ifstream cpuStat("/proc/stat");
            std::string cpuLabel;
            uint64_t user = 0, nice = 0, system = 0, idle = 0, iowait = 0;
            uint64_t irq = 0, softirq = 0, steal = 0;
            if (cpuStat >> cpuLabel >> user >> nice >> system >> idle >> iowait >>
                    irq >> softirq >> steal &&
                cpuLabel == "cpu")
            {
                const uint64_t total = user + nice + system + idle + iowait + irq + softirq + steal;
                const uint64_t idleTotal = idle + iowait;
                if (previousCpuTimes.has_value())
                {
                    const auto [previousTotal, previousIdle] = *previousCpuTimes;
                    if (total > previousTotal && idleTotal >= previousIdle)
                    {
                        const uint64_t elapsed = total - previousTotal;
                        const uint64_t busy = elapsed - (idleTotal - previousIdle);
                        telemetry.cpuUsagePercent =
                            std::clamp(100.0 * static_cast<double>(busy) / elapsed, 0.0, 100.0);
                    }
                }
                previousCpuTimes = std::pair{total, idleTotal};
            }
        }

        {
            std::ifstream memoryInfo("/proc/meminfo");
            std::string key, unit;
            uint64_t value = 0, totalKb = 0, availableKb = 0;
            while (memoryInfo >> key >> value >> unit)
            {
                if (key == "MemTotal:")
                    totalKb = value;
                else if (key == "MemAvailable:")
                    availableKb = value;
            }
            if (totalKb > 0 && availableKb <= totalKb)
                telemetry.memoryUsagePercent =
                    100.0 * static_cast<double>(totalKb - availableKb) / totalKb;
        }

        for (const char *temperaturePath : {
                 "/sys/class/thermal/thermal_zone0/temp",
                 "/sys/class/thermal/thermal_zone1/temp"})
        {
            std::ifstream temperatureFile(temperaturePath);
            double rawTemperature = 0.0;
            if (temperatureFile >> rawTemperature && rawTemperature > 0.0)
            {
                telemetry.cpuTemperatureCelsius =
                    rawTemperature > 1000.0 ? rawTemperature / 1000.0 : rawTemperature;
                break;
            }
        }

        {
            struct ifaddrs *interfaces = nullptr;
            if (getifaddrs(&interfaces) == 0)
            {
                for (const struct ifaddrs *interface = interfaces;
                     interface != nullptr; interface = interface->ifa_next)
                {
                    if (interface->ifa_addr == nullptr ||
                        (interface->ifa_flags & IFF_LOOPBACK) != 0 ||
                        interface->ifa_addr->sa_family != AF_INET)
                        continue;

                    char address[INET_ADDRSTRLEN]{};
                    const auto *ipv4 = reinterpret_cast<const sockaddr_in *>(interface->ifa_addr);
                    if (inet_ntop(AF_INET, &ipv4->sin_addr, address, sizeof(address)) != nullptr)
                    {
                        telemetry.ipAddress = address;
                        break;
                    }
                }
                freeifaddrs(interfaces);
            }
        }

        {
            uint64_t totalBytes = 0;
            std::error_code error;
            for (const auto &entry : std::filesystem::directory_iterator("/sys/class/net", error))
            {
                if (error || entry.path().filename() == "lo")
                    continue;
                for (const char *counter : {"rx_bytes", "tx_bytes"})
                {
                    std::ifstream counterFile(entry.path() / "statistics" / counter);
                    uint64_t value = 0;
                    if (counterFile >> value)
                        totalBytes += value;
                }
            }
            const Clock::time_point now = Clock::now();
            if (previousNetworkBytes.has_value())
            {
                const double elapsed =
                    std::chrono::duration<double>(now - previousNetworkSample).count();
                if (totalBytes >= *previousNetworkBytes && elapsed > 0.0)
                {
                    telemetry.networkUsageMbps =
                        static_cast<double>(totalBytes - *previousNetworkBytes) * 8.0 /
                        elapsed / 1'000'000.0;
                }
            }
            previousNetworkBytes = totalBytes;
            previousNetworkSample = now;
        }

        struct statvfs diskStats{};
        if (statvfs("/", &diskStats) == 0 && diskStats.f_blocks > 0)
        {
            const double total = static_cast<double>(diskStats.f_blocks) * diskStats.f_frsize;
            const double available = static_cast<double>(diskStats.f_bavail) * diskStats.f_frsize;
            telemetry.diskUsagePercent =
                std::clamp((total - available) * 100.0 / total, 0.0, 100.0);
        }

        return telemetry;
    }

    std::vector<CameraDevice> getAvailableCameras()
    {
        std::vector<CameraDevice> devices;
        struct StableDeviceLink
        {
            std::string identity;
            std::string path;
        };
        std::unordered_map<std::string, StableDeviceLink> stableLinksByDevice;
        std::error_code error;
        for (const std::filesystem::path &linkDirectory :
             {std::filesystem::path("/dev/v4l/by-path"), std::filesystem::path("/dev/v4l/by-id")})
        {
            error.clear();
            if (!std::filesystem::exists(linkDirectory, error))
                continue;
            for (const auto &entry : std::filesystem::directory_iterator(linkDirectory, error))
            {
                if (error)
                    break;
                std::error_code linkError;
                const std::string canonicalPath = std::filesystem::canonical(entry.path(), linkError).string();
                if (!linkError)
                    stableLinksByDevice[canonicalPath] = {
                        linkDirectory.filename().string() + ":" + entry.path().filename().string(),
                        entry.path().string(),
                    };
            }
        }

        const std::filesystem::path videoRoot("/dev");
        error.clear();
        for (const auto &entry : std::filesystem::directory_iterator(videoRoot, error))
        {
            if (error)
                break;
            const std::string filename = entry.path().filename().string();
            if (filename.size() <= 5 || filename.rfind("video", 0) != 0 ||
                !std::all_of(filename.begin() + 5, filename.end(), [](unsigned char ch)
                             { return std::isdigit(ch); }))
                continue;

            const std::string devicePath = entry.path().string();
            const int descriptor = open(devicePath.c_str(), O_RDONLY | O_NONBLOCK);
            if (descriptor < 0)
                continue;

            v4l2_capability capability{};
            if (xioctl(descriptor, VIDIOC_QUERYCAP, &capability) < 0)
            {
                close(descriptor);
                continue;
            }
            const uint32_t capabilities = capability.device_caps != 0
                                              ? capability.device_caps
                                              : capability.capabilities;
            const bool singlePlane = (capabilities & V4L2_CAP_VIDEO_CAPTURE) != 0;
            const bool multiPlane = (capabilities & V4L2_CAP_VIDEO_CAPTURE_MPLANE) != 0;
            if ((!singlePlane && !multiPlane) || (capabilities & V4L2_CAP_STREAMING) == 0)
            {
                close(descriptor);
                continue;
            }

            std::string identity;
            std::string capturePath = devicePath;
            std::error_code canonicalError;
            const std::string canonicalDevice = std::filesystem::canonical(entry.path(), canonicalError).string();
            if (const auto stable = stableLinksByDevice.find(canonicalDevice);
                !canonicalError && stable != stableLinksByDevice.end())
            {
                identity = stable->second.identity;
                capturePath = stable->second.path;
            }
            else if (capability.bus_info[0] != '\0')
                identity = reinterpret_cast<const char *>(capability.bus_info);
            else
                identity = std::filesystem::canonical(
                               std::filesystem::path("/sys/class/video4linux") / filename / "device", error)
                               .string();
            if (identity.empty())
                identity = devicePath;

            std::vector<CameraMode> modes = enumerateModes(
                descriptor, singlePlane ? V4L2_BUF_TYPE_VIDEO_CAPTURE : V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE);
            close(descriptor);

            devices.push_back({
                .name = reinterpret_cast<const char *>(capability.card),
                .path = capturePath,
                .id = stableCameraId(identity),
                .supportedModes = std::move(modes),
                .autoExposureControl = "",
                .exposureControl = "",
                .backlightCompensationControl = "",
                .brightnessControl = "",
                .gainControl = "",
            });
        }
        return devices;
    }

    cv::VideoCapture createVideoCapture(const CameraSettings &settings)
    {
        auto logger = Logger::get("Platform");
        logger->debug("Creating VideoCapture for camera '{}' ({}) with settings: modeIndex={}, autoExposure={}, exposure={}, backlightCompensation={}, brightness={}, gain={}",
                      settings.device.name, settings.device.path,
                      settings.modeIndex, settings.autoExposure, settings.exposure,
                      static_cast<uint8_t>(settings.backlightCompensation), settings.brightness, settings.gain);

        cv::VideoCapture capture(settings.device.path, cv::CAP_V4L2);
        if (!capture.isOpened())
            return capture;

        int fourcc = 0;
        switch (settings.getMode().format)
        {
        case CameraFormat::MJPEG:
            logger->trace("Setting VideoCapture FOURCC to MJPG");
            fourcc = cv::VideoWriter::fourcc('M', 'J', 'P', 'G');
            break;
        case CameraFormat::YUYV:
            logger->trace("Setting VideoCapture FOURCC to YUYV");
            fourcc = cv::VideoWriter::fourcc('Y', 'U', 'Y', 'V');
            break;
        case CameraFormat::GRAY8:
            logger->trace("Setting VideoCapture FOURCC to GRAY8");
            fourcc = cv::VideoWriter::fourcc('G', 'R', 'E', 'Y');
            break;
        default:
            throw std::runtime_error("Unsupported camera format");
        }

        capture.set(cv::CAP_PROP_FOURCC, fourcc);
        logger->trace("Setting FRAME_WIDTH to {}", settings.getMode().width);
        capture.set(cv::CAP_PROP_FRAME_WIDTH, settings.getMode().width);
        logger->trace("Setting FRAME_HEIGHT to {}", settings.getMode().height);
        capture.set(cv::CAP_PROP_FRAME_HEIGHT, settings.getMode().height);
        logger->trace("Setting FPS to {}", settings.getMode().framerate);
        capture.set(cv::CAP_PROP_FPS, settings.getMode().framerate);
        logger->trace("Setting AUTO_EXPOSURE to {}", settings.autoExposure ? 3.0 : 1.0);
        capture.set(cv::CAP_PROP_AUTO_EXPOSURE, settings.autoExposure ? 3.0 : 1.0);
        if (!settings.autoExposure)
        {
            logger->trace("Setting EXPOSURE to {}", settings.exposure);
            capture.set(cv::CAP_PROP_EXPOSURE, settings.exposure);
        }
        logger->trace("Setting BRIGHTNESS to {}", settings.brightness);
        capture.set(cv::CAP_PROP_BRIGHTNESS, settings.brightness);
        logger->trace("Setting GAIN to {}", settings.gain);
        capture.set(cv::CAP_PROP_GAIN, settings.gain);
        return capture;
    }

    bool applyCameraSettings(cv::VideoCapture &capture,
                             const CameraSettings &current,
                             const CameraSettings &updated)
    {
        bool applied = true;
        const auto set = [&capture, &applied](int property, double value)
        {
            if (!capture.set(property, value))
                applied = false;
        };

        if (current.autoExposure != updated.autoExposure)
            set(cv::CAP_PROP_AUTO_EXPOSURE, updated.autoExposure ? 3.0 : 1.0);
        if (!updated.autoExposure &&
            (current.autoExposure || current.exposure != updated.exposure))
            set(cv::CAP_PROP_EXPOSURE, updated.exposure);
        if (current.brightness != updated.brightness)
            set(cv::CAP_PROP_BRIGHTNESS, updated.brightness);
        if (current.gain != updated.gain)
            set(cv::CAP_PROP_GAIN, updated.gain);
        return applied;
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

        logger->debug("Started create_ap with PID {}", pid);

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

        logger->debug("MAC address of wlan0: {}", macAddress);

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

        logger->debug("Setting up GPIO pin {} for radio switch", RADIO_SWITCH_GPIO_PIN);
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