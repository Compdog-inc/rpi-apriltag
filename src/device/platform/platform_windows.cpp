#include "device/platform.h"
#include "logger.h"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <dshow.h>
#include <dvdmedia.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <oleauto.h>
#include <winreg.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <tuple>
#include <vector>

namespace
{
    inline constexpr GUID videoInfo2Format{
        0xf72a76A0, 0xeb0a, 0x11d0, {0xac, 0xe4, 0x00, 0x00, 0xc0, 0xcc, 0x16, 0xba}};

    struct ComInitialization
    {
        HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        ~ComInitialization()
        {
            if (SUCCEEDED(result))
                CoUninitialize();
        }
    };

    std::string toUtf8(const wchar_t *value)
    {
        if (value == nullptr)
            return {};
        const int length = WideCharToMultiByte(CP_UTF8, 0, value, -1, nullptr, 0, nullptr, nullptr);
        if (length <= 1)
            return {};
        std::string result(static_cast<size_t>(length), '\0');
        WideCharToMultiByte(CP_UTF8, 0, value, -1, result.data(), length, nullptr, nullptr);
        result.pop_back();
        return result;
    }

    std::string registryString(const wchar_t *path, const wchar_t *name)
    {
        DWORD size = 0;
        if (RegGetValueW(HKEY_LOCAL_MACHINE, path, name, RRF_RT_REG_SZ, nullptr,
                         nullptr, &size) != ERROR_SUCCESS ||
            size < sizeof(wchar_t))
            return {};

        std::vector<wchar_t> value(size / sizeof(wchar_t));
        if (RegGetValueW(HKEY_LOCAL_MACHINE, path, name, RRF_RT_REG_SZ, nullptr,
                         value.data(), &size) != ERROR_SUCCESS)
            return {};
        return toUtf8(value.data());
    }

    uint64_t fileTimeValue(const FILETIME &time)
    {
        ULARGE_INTEGER value{};
        value.LowPart = time.dwLowDateTime;
        value.HighPart = time.dwHighDateTime;
        return value.QuadPart;
    }

    std::string primaryIpAddress()
    {
        ULONG size = 0;
        constexpr ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
                                GAA_FLAG_SKIP_DNS_SERVER;
        if (GetAdaptersAddresses(AF_INET, flags, nullptr, nullptr, &size) != ERROR_BUFFER_OVERFLOW)
            return {};

        std::vector<uint8_t> buffer(size);
        auto *adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data());
        if (GetAdaptersAddresses(AF_INET, flags, nullptr, adapters, &size) != NO_ERROR)
            return {};

        for (auto *adapter = adapters; adapter != nullptr; adapter = adapter->Next)
        {
            if (adapter->OperStatus != IfOperStatusUp || adapter->IfType == IF_TYPE_SOFTWARE_LOOPBACK)
                continue;
            for (auto *address = adapter->FirstUnicastAddress; address != nullptr; address = address->Next)
            {
                if (address->Address.lpSockaddr == nullptr ||
                    address->Address.lpSockaddr->sa_family != AF_INET)
                    continue;

                const auto *ipv4 = reinterpret_cast<const sockaddr_in *>(address->Address.lpSockaddr);
                const uint32_t hostAddress = ntohl(ipv4->sin_addr.s_addr);
                if ((hostAddress >> 24) == 127 || (hostAddress >> 16) == 0xA9FE)
                    continue;

                char text[INET_ADDRSTRLEN]{};
                if (InetNtopA(AF_INET, const_cast<IN_ADDR *>(&ipv4->sin_addr), text, sizeof(text)) != nullptr)
                    return text;
            }
        }
        return {};
    }

    std::optional<double> applicationDiskUsagePercent()
    {
        std::wstring executable(32768, L'\0');
        const DWORD length = GetModuleFileNameW(nullptr, executable.data(),
                                                static_cast<DWORD>(executable.size()));
        if (length == 0 || length >= executable.size())
            return std::nullopt;
        executable.resize(length);

        std::wstring volume(32768, L'\0');
        if (!GetVolumePathNameW(executable.c_str(), volume.data(),
                                static_cast<DWORD>(volume.size())))
            return std::nullopt;

        ULARGE_INTEGER available{}, total{}, free{};
        if (!GetDiskFreeSpaceExW(volume.c_str(), &available, &total, &free) || total.QuadPart == 0)
            return std::nullopt;
        const double used = static_cast<double>(total.QuadPart - free.QuadPart);
        return std::clamp(used * 100.0 / static_cast<double>(total.QuadPart), 0.0, 100.0);
    }

    std::string stableCameraId(const std::string &devicePath)
    {
        uint64_t hash = 14695981039346656037ull;
        for (const unsigned char character : devicePath)
        {
            hash ^= character;
            hash *= 1099511628211ull;
        }
        std::ostringstream result;
        result << "camera-" << std::hex << hash;
        return result.str();
    }

    void releaseMediaType(AM_MEDIA_TYPE *mediaType)
    {
        if (mediaType == nullptr)
            return;
        if (mediaType->cbFormat != 0)
            CoTaskMemFree(mediaType->pbFormat);
        if (mediaType->pUnk != nullptr)
            mediaType->pUnk->Release();
        CoTaskMemFree(mediaType);
    }

    std::vector<CameraMode> enumerateModes(IMoniker *moniker)
    {
        std::vector<CameraMode> modes;
        IBaseFilter *filter = nullptr;
        if (FAILED(moniker->BindToObject(nullptr, nullptr, IID_IBaseFilter, reinterpret_cast<void **>(&filter))))
            return modes;

        IEnumPins *pins = nullptr;
        if (SUCCEEDED(filter->EnumPins(&pins)))
        {
            IPin *pin = nullptr;
            while (pins->Next(1, &pin, nullptr) == S_OK)
            {
                IAMStreamConfig *streamConfig = nullptr;
                if (SUCCEEDED(pin->QueryInterface(IID_IAMStreamConfig, reinterpret_cast<void **>(&streamConfig))))
                {
                    int count = 0;
                    int capabilitySize = 0;
                    if (SUCCEEDED(streamConfig->GetNumberOfCapabilities(&count, &capabilitySize)))
                    {
                        std::vector<BYTE> capabilities(static_cast<size_t>(capabilitySize));
                        for (int index = 0; index < count; ++index)
                        {
                            AM_MEDIA_TYPE *mediaType = nullptr;
                            if (FAILED(streamConfig->GetStreamCaps(index, &mediaType, capabilities.data())))
                                continue;

                            if (mediaType->pbFormat != nullptr &&
                                (mediaType->formattype == FORMAT_VideoInfo ||
                                 mediaType->formattype == videoInfo2Format))
                            {
                                const BITMAPINFOHEADER *bitmap = nullptr;
                                REFERENCE_TIME frameInterval = 0;
                                if (mediaType->formattype == FORMAT_VideoInfo)
                                {
                                    const auto *info = reinterpret_cast<const VIDEOINFOHEADER *>(mediaType->pbFormat);
                                    bitmap = &info->bmiHeader;
                                    frameInterval = info->AvgTimePerFrame;
                                }
                                else
                                {
                                    const auto *info = reinterpret_cast<const VIDEOINFOHEADER2 *>(mediaType->pbFormat);
                                    bitmap = &info->bmiHeader;
                                    frameInterval = info->AvgTimePerFrame;
                                }
                                const int width = bitmap->biWidth;
                                const int height = std::abs(bitmap->biHeight);
                                const int fps = frameInterval > 0
                                                    ? static_cast<int>(10000000 / frameInterval)
                                                    : 0;
                                CameraFormat format;
                                bool supported = true;
                                if (mediaType->subtype == MEDIASUBTYPE_MJPG)
                                    format = CameraFormat::MJPEG;
                                else if (mediaType->subtype == MEDIASUBTYPE_YUY2)
                                    format = CameraFormat::YUYV;
                                else
                                    supported = false;

                                if (supported && width > 0 && height > 0 && fps > 0 &&
                                    width <= UINT16_MAX && height <= UINT16_MAX && fps <= UINT16_MAX)
                                {
                                    modes.push_back({
                                        .format = format,
                                        .encoding = CameraEncoding::BGR,
                                        .width = static_cast<uint16_t>(width),
                                        .height = static_cast<uint16_t>(height),
                                        .framerate = static_cast<uint16_t>(fps),
                                    });
                                }
                            }
                            releaseMediaType(mediaType);
                        }
                    }
                    streamConfig->Release();
                }
                pin->Release();
            }
            pins->Release();
        }
        filter->Release();

        std::sort(modes.begin(), modes.end(), [](const CameraMode &left, const CameraMode &right)
                  { return std::tie(left.width, left.height, left.framerate, left.format) <
                           std::tie(right.width, right.height, right.framerate, right.format); });
        modes.erase(std::unique(modes.begin(), modes.end(), [](const CameraMode &left, const CameraMode &right)
                                { return left.width == right.width && left.height == right.height &&
                                         left.framerate == right.framerate && left.format == right.format; }),
                    modes.end());
        if (modes.size() > 255)
            modes.resize(255);
        return modes;
    }
}

namespace platform
{
    std::string getName()
    {
        return "Windows";
    }

    SystemTelemetry getSystemTelemetry()
    {
        using Clock = std::chrono::steady_clock;
        static std::optional<std::array<uint64_t, 3>> previousCpuTimes;
        static std::optional<uint64_t> previousNetworkBytes;
        static Clock::time_point previousNetworkSample;

        SystemTelemetry telemetry;
        const std::string productName = registryString(
            L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"ProductName");
        const std::string displayVersion = registryString(
            L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"DisplayVersion");
        const std::string build = registryString(
            L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"CurrentBuild");
        telemetry.imageVersion = productName;
        if (!displayVersion.empty())
            telemetry.imageVersion += (telemetry.imageVersion.empty() ? "" : " ") + displayVersion;
        if (!build.empty())
            telemetry.imageVersion += " (Build " + build + ")";
        if (telemetry.imageVersion.empty())
            telemetry.imageVersion = "Windows";

        telemetry.hardwareModel = registryString(
            L"HARDWARE\\DESCRIPTION\\System\\BIOS", L"SystemProductName");
        if (telemetry.hardwareModel.empty())
            telemetry.hardwareModel = registryString(
                L"HARDWARE\\DESCRIPTION\\System\\BIOS", L"SystemFamily");
        telemetry.gpuAcceleration = "CPU";
        telemetry.ipAddress = primaryIpAddress();
        telemetry.diskUsagePercent = applicationDiskUsagePercent();

        MEMORYSTATUSEX memory{};
        memory.dwLength = sizeof(memory);
        if (GlobalMemoryStatusEx(&memory) && memory.ullTotalPhys > 0)
        {
            telemetry.memoryUsagePercent =
                100.0 * static_cast<double>(memory.ullTotalPhys - memory.ullAvailPhys) /
                static_cast<double>(memory.ullTotalPhys);
        }

        FILETIME idle{}, kernel{}, user{};
        if (GetSystemTimes(&idle, &kernel, &user))
        {
            const std::array<uint64_t, 3> current{
                fileTimeValue(idle), fileTimeValue(kernel), fileTimeValue(user)};
            if (previousCpuTimes.has_value())
            {
                const auto &previous = *previousCpuTimes;
                const uint64_t idleDelta = current[0] - previous[0];
                const uint64_t totalDelta =
                    (current[1] - previous[1]) + (current[2] - previous[2]);
                if (totalDelta > 0)
                {
                    telemetry.cpuUsagePercent = std::clamp(
                        100.0 * static_cast<double>(totalDelta - idleDelta) /
                            static_cast<double>(totalDelta),
                        0.0, 100.0);
                }
            }
            previousCpuTimes = current;
        }

        MIB_IF_TABLE2 *interfaces = nullptr;
        if (GetIfTable2(&interfaces) == NO_ERROR && interfaces != nullptr)
        {
            uint64_t totalBytes = 0;
            for (ULONG index = 0; index < interfaces->NumEntries; ++index)
            {
                const MIB_IF_ROW2 &interfaceRow = interfaces->Table[index];
                if (interfaceRow.OperStatus == IfOperStatusUp &&
                    interfaceRow.Type != IF_TYPE_SOFTWARE_LOOPBACK)
                    totalBytes += interfaceRow.InOctets + interfaceRow.OutOctets;
            }
            FreeMibTable(interfaces);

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

        return telemetry;
    }

    std::vector<CameraDevice> getAvailableCameras()
    {
        std::vector<CameraDevice> devices;

        ComInitialization com;
        ICreateDevEnum *deviceEnumerator = nullptr;
        if (FAILED(CoCreateInstance(CLSID_SystemDeviceEnum, nullptr, CLSCTX_INPROC_SERVER,
                                    IID_ICreateDevEnum, reinterpret_cast<void **>(&deviceEnumerator))))
            throw std::runtime_error("Unable to enumerate Windows video devices");

        IEnumMoniker *monikers = nullptr;
        const HRESULT enumerateResult = deviceEnumerator->CreateClassEnumerator(
            CLSID_VideoInputDeviceCategory, &monikers, 0);
        deviceEnumerator->Release();
        if (enumerateResult != S_OK || monikers == nullptr)
            return devices;

        IMoniker *moniker = nullptr;
        int index = 0;
        while (monikers->Next(1, &moniker, nullptr) == S_OK)
        {
            std::string name;
            std::string devicePath;
            IPropertyBag *properties = nullptr;
            if (SUCCEEDED(moniker->BindToStorage(nullptr, nullptr, IID_IPropertyBag,
                                                 reinterpret_cast<void **>(&properties))))
            {
                VARIANT value;
                VariantInit(&value);
                if (SUCCEEDED(properties->Read(L"FriendlyName", &value, nullptr)) && value.vt == VT_BSTR)
                    name = toUtf8(value.bstrVal);
                VariantClear(&value);

                VariantInit(&value);
                if (SUCCEEDED(properties->Read(L"DevicePath", &value, nullptr)) && value.vt == VT_BSTR)
                    devicePath = toUtf8(value.bstrVal);
                VariantClear(&value);
                properties->Release();
            }

            if (devicePath.empty())
            {
                LPOLESTR displayName = nullptr;
                if (SUCCEEDED(moniker->GetDisplayName(nullptr, nullptr, &displayName)))
                {
                    devicePath = toUtf8(displayName);
                    CoTaskMemFree(displayName);
                }
            }
            if (name.empty())
                name = "Video camera " + std::to_string(index + 1);
            if (devicePath.empty())
                devicePath = name + ":" + std::to_string(index);

            std::vector<CameraMode> modes = enumerateModes(moniker);
            if (modes.empty())
            {
                modes.push_back({
                    .format = CameraFormat::MJPEG,
                    .encoding = CameraEncoding::BGR,
                    .width = 640,
                    .height = 480,
                    .framerate = 30,
                });
            }
            devices.push_back({
                .name = name,
                .path = std::to_string(index),
                .id = stableCameraId(devicePath),
                .supportedModes = std::move(modes),
                .autoExposureControl = "",
                .exposureControl = "",
                .backlightCompensationControl = "",
                .brightnessControl = "",
                .gainControl = "",
            });
            moniker->Release();
            ++index;
        }
        monikers->Release();
        return devices;
    }

    cv::VideoCapture createVideoCapture(const CameraSettings &settings)
    {
        auto logger = Logger::get("Platform");
        logger->trace("Creating VideoCapture for camera '{}' ({}) with settings: modeIndex={}, autoExposure={}, exposure={}, backlightCompensation={}, brightness={}, gain={}",
                      settings.device.name, settings.device.path,
                      settings.modeIndex, settings.autoExposure, settings.exposure,
                      static_cast<uint8_t>(settings.backlightCompensation), settings.brightness, settings.gain);

        cv::VideoCapture cap = cv::VideoCapture(std::stoi(settings.device.path), cv::CAP_DSHOW);

        switch (settings.getMode().format)
        {
        case CameraFormat::MJPEG:
            logger->trace("Setting VideoCapture FOURCC to MJPG");
            cap.set(cv::CAP_PROP_FOURCC, cv::VideoWriter::fourcc('M', 'J', 'P', 'G'));
            break;
        case CameraFormat::YUYV:
            logger->trace("Setting VideoCapture FOURCC to YUY2");
            cap.set(cv::CAP_PROP_FOURCC, cv::VideoWriter::fourcc('Y', 'U', 'Y', '2'));
            break;
        case CameraFormat::GRAY8:
            logger->trace("Setting VideoCapture FOURCC to GREY");
            cap.set(cv::CAP_PROP_FOURCC, cv::VideoWriter::fourcc('G', 'R', 'E', 'Y'));
            break;
        default:
            throw std::runtime_error("Unsupported camera format");
        }

        logger->trace("Setting FRAME_WIDTH to {}", settings.getMode().width);
        cap.set(cv::CAP_PROP_FRAME_WIDTH, settings.getMode().width);
        logger->trace("Setting FRAME_HEIGHT to {}", settings.getMode().height);
        cap.set(cv::CAP_PROP_FRAME_HEIGHT, settings.getMode().height);
        logger->trace("Setting FPS to {}", settings.getMode().framerate);
        cap.set(cv::CAP_PROP_FPS, settings.getMode().framerate);

        logger->trace("Setting AUTO_EXPOSURE to {}", settings.autoExposure ? 0.75 : 0.25);
        cap.set(cv::CAP_PROP_AUTO_EXPOSURE, settings.autoExposure ? 0.75 : 0.25);
        if (!settings.autoExposure)
        {
            logger->trace("Setting EXPOSURE to {}", settings.exposure);
            cap.set(cv::CAP_PROP_EXPOSURE, settings.exposure);
        }
        logger->trace("Setting BACKLIGHT to {}", static_cast<double>(settings.backlightCompensation));
        cap.set(cv::CAP_PROP_BACKLIGHT, static_cast<double>(settings.backlightCompensation));
        logger->trace("Setting BRIGHTNESS to {}", settings.brightness);
        cap.set(cv::CAP_PROP_BRIGHTNESS, settings.brightness);
        logger->trace("Setting GAIN to {}", settings.gain);
        cap.set(cv::CAP_PROP_GAIN, settings.gain);

        return cap;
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
            set(cv::CAP_PROP_AUTO_EXPOSURE, updated.autoExposure ? 0.75 : 0.25);
        if (!updated.autoExposure &&
            (current.autoExposure || current.exposure != updated.exposure))
            set(cv::CAP_PROP_EXPOSURE, updated.exposure);
        if (current.backlightCompensation != updated.backlightCompensation)
            set(cv::CAP_PROP_BACKLIGHT, static_cast<double>(updated.backlightCompensation));
        if (current.brightness != updated.brightness)
            set(cv::CAP_PROP_BRIGHTNESS, updated.brightness);
        if (current.gain != updated.gain)
            set(cv::CAP_PROP_GAIN, updated.gain);
        return applied;
    }

    bool isRadioSwitchEnabled()
    {
        // Windows doesn't have a radio switch
        return false;
    }

    void setupAccessPoint()
    {
        // unimplemented
        auto logger = Logger::get("Platform");
        logger->warn("setupAccessPoint is not implemented on Windows");
    }

    void enableRadio()
    {
        // unimplemented
        auto logger = Logger::get("Platform");
        logger->warn("enableRadio is not implemented on Windows");
    }

    void disableRadio()
    {
        // unimplemented
        auto logger = Logger::get("Platform");
        logger->warn("disableRadio is not implemented on Windows");
    }
}