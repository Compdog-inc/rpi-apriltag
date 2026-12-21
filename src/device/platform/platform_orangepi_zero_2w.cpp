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
#include <mutex>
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

    std::optional<CameraControlRange> controlRange(int descriptor, uint32_t id)
    {
        v4l2_queryctrl control{};
        control.id = id;
        if (xioctl(descriptor, VIDIOC_QUERYCTRL, &control) < 0 ||
            (control.flags & (V4L2_CTRL_FLAG_DISABLED | V4L2_CTRL_FLAG_READ_ONLY)) ||
            control.minimum > control.maximum)
            return std::nullopt;
        return CameraControlRange{control.minimum, control.maximum, std::max(1, static_cast<int>(control.step))};
    }

    CameraControlRanges cameraControlRanges(int descriptor)
    {
        return {controlRange(descriptor, V4L2_CID_EXPOSURE_ABSOLUTE),
                controlRange(descriptor, V4L2_CID_BRIGHTNESS),
                controlRange(descriptor, V4L2_CID_GAIN),
                controlRange(descriptor, V4L2_CID_BACKLIGHT_COMPENSATION)};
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
    std::vector<std::string> getAvailableSerialDevices()
    {
        const std::filesystem::path ttyRoot("/sys/class/tty");
        std::vector<std::string> result;
        for (const auto &entry : std::filesystem::directory_iterator(ttyRoot))
        {
            const auto device = std::filesystem::path("/dev") / entry.path().filename();
            if (std::filesystem::exists(entry.path() / "device") &&
                std::filesystem::is_character_file(device))
                result.push_back(device.string());
        }
        std::sort(result.begin(), result.end());
        return result;
    }

    std::string getName()
    {
        return "Orange Pi Zero 2W";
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
            const auto ranges = cameraControlRanges(descriptor);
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
                .controlRanges = ranges,
            });
        }
        return devices;
    }

    cv::VideoCapture createVideoCapture(const CameraSettings &settings)
    {
        auto logger = Logger::get("Platform");
        static std::once_flag timeoutSetting;
        std::call_once(timeoutSetting, []
        {
            if (std::getenv("OPENCV_VIDEOIO_V4L_SELECT_TIMEOUT") == nullptr)
                setenv("OPENCV_VIDEOIO_V4L_SELECT_TIMEOUT", "1", 0);
        });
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
        bool buffered = false;
        for (int count : {2, 3, 4})
        {
            if (capture.set(cv::CAP_PROP_BUFFERSIZE, count))
            {
                logger->info("Camera '{}' V4L2 buffer count: {}", settings.device.path,
                             capture.get(cv::CAP_PROP_BUFFERSIZE));
                buffered = true;
                break;
            }
        }
        if (!buffered)
            logger->warn("Camera '{}' did not accept a V4L2 buffer count of 2, 3 or 4", settings.device.path);
        logger->info("Camera '{}' V4L2 configured: {}x{} {:.2f} fps, FOURCC {}",
                     settings.device.path, capture.get(cv::CAP_PROP_FRAME_WIDTH),
                     capture.get(cv::CAP_PROP_FRAME_HEIGHT), capture.get(cv::CAP_PROP_FPS),
                     static_cast<unsigned>(capture.get(cv::CAP_PROP_FOURCC)));
        applyAutoExposure(capture, settings.autoExposure, settings.exposure);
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
            applied = applyAutoExposure(capture, updated.autoExposure, updated.exposure) && applied;
        if (!updated.autoExposure &&
            (!current.autoExposure && current.exposure != updated.exposure))
            set(cv::CAP_PROP_EXPOSURE, updated.exposure);
        if (current.brightness != updated.brightness)
            set(cv::CAP_PROP_BRIGHTNESS, updated.brightness);
        if (current.gain != updated.gain)
            set(cv::CAP_PROP_GAIN, updated.gain);
        return applied;
    }

    bool applyAutoExposure(cv::VideoCapture &capture, bool enabled, int32_t exposure)
    {
        bool ok = capture.set(cv::CAP_PROP_AUTO_EXPOSURE, enabled ? 3.0 : 1.0);
        if (enabled && !ok)
            ok = capture.set(cv::CAP_PROP_AUTO_EXPOSURE, 0.0);
        if (!enabled && ok)
            ok = capture.set(cv::CAP_PROP_EXPOSURE, exposure);
        return ok;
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
        for (const auto &arg : args)
        {
            argv.push_back(const_cast<char *>(arg.c_str()));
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