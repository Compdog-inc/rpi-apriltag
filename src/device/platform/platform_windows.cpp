// Must include winsock2.h before windows.h
#include <winsock2.h>

// Rest of the includes
#include <dshow.h>
#include <dvdmedia.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <oleauto.h>
#include <strmif.h>
#include <windows.h>
#include <winreg.h>
#include <ws2tcpip.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <tuple>
#include <type_traits>
#include <vector>

#include "WindowsUtf8.h"
#include "device/platform.h"
#include "logger.h"

namespace {
    inline constexpr GUID videoInfo2Format{
        0xf72a76A0, 0xeb0a, 0x11d0, {0xac, 0xe4, 0x00, 0x00, 0xc0, 0xcc, 0x16, 0xba}};

    struct ComInitialization {
        HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        ~ComInitialization() {
            if (SUCCEEDED(result)) CoUninitialize();
        }
    };

    using windows_platform_detail::toUtf8;

    std::string stableCameraId(const std::string& devicePath) {
        uint64_t hash = 14695981039346656037ull;
        for (const unsigned char character : devicePath) {
            hash ^= character;
            hash *= 1099511628211ull;
        }
        std::ostringstream result;
        result << "camera-" << std::hex << hash;
        return result.str();
    }

    void releaseMediaType(AM_MEDIA_TYPE* mediaType) {
        if (mediaType == nullptr) return;
        if (mediaType->cbFormat != 0) CoTaskMemFree(mediaType->pbFormat);
        if (mediaType->pUnk != nullptr) mediaType->pUnk->Release();
        CoTaskMemFree(mediaType);
    }

    CameraControlRanges cameraControlRanges(IMoniker* moniker) {
        CameraControlRanges result;
        IBaseFilter* filter = nullptr;
        if (FAILED(moniker->BindToObject(nullptr, nullptr, IID_IBaseFilter,
                                         reinterpret_cast<void**>(&filter))))
            return result;
        const auto query = [&](IUnknown* source) {
            IAMCameraControl* camera = nullptr;
            if (SUCCEEDED(source->QueryInterface(IID_IAMCameraControl,
                                                 reinterpret_cast<void**>(&camera)))) {
                long min = 0, max = 0, step = 0, value = 0, flags = 0;
                if (SUCCEEDED(camera->GetRange(CameraControl_Exposure, &min, &max, &step, &value,
                                               &flags)) &&
                    min <= max)
                    result.exposure =
                        CameraControlRange{static_cast<int>(min), static_cast<int>(max),
                                           std::max(1, static_cast<int>(step))};
                camera->Release();
            }
            IAMVideoProcAmp* amp = nullptr;
            if (SUCCEEDED(
                    source->QueryInterface(IID_IAMVideoProcAmp, reinterpret_cast<void**>(&amp)))) {
                const auto range = [&](long property, std::optional<CameraControlRange>& target) {
                    long min = 0, max = 0, step = 0, value = 0, flags = 0;
                    if (SUCCEEDED(amp->GetRange(property, &min, &max, &step, &value, &flags)) &&
                        min <= max)
                        target = CameraControlRange{static_cast<int>(min), static_cast<int>(max),
                                                    std::max(1, static_cast<int>(step))};
                };
                range(VideoProcAmp_Brightness, result.brightness);
                range(VideoProcAmp_Gain, result.gain);
                range(VideoProcAmp_BacklightCompensation, result.backlightCompensation);
                amp->Release();
            }
        };
        query(filter);
        if (!result.exposure || !result.brightness || !result.gain ||
            !result.backlightCompensation) {
            IEnumPins* pins = nullptr;
            if (SUCCEEDED(filter->EnumPins(&pins))) {
                IPin* pin = nullptr;
                while (pins->Next(1, &pin, nullptr) == S_OK) {
                    query(pin);
                    pin->Release();
                }
                pins->Release();
            }
        }
        filter->Release();
        return result;
    }

    std::vector<CameraMode> enumerateModes(IMoniker* moniker) {
        std::vector<CameraMode> modes;
        IBaseFilter* filter = nullptr;
        if (FAILED(moniker->BindToObject(nullptr, nullptr, IID_IBaseFilter,
                                         reinterpret_cast<void**>(&filter))))
            return modes;

        IEnumPins* pins = nullptr;
        if (SUCCEEDED(filter->EnumPins(&pins))) {
            IPin* pin = nullptr;
            while (pins->Next(1, &pin, nullptr) == S_OK) {
                IAMStreamConfig* streamConfig = nullptr;
                if (SUCCEEDED(pin->QueryInterface(IID_IAMStreamConfig,
                                                  reinterpret_cast<void**>(&streamConfig)))) {
                    int count = 0;
                    int capabilitySize = 0;
                    if (SUCCEEDED(streamConfig->GetNumberOfCapabilities(&count, &capabilitySize))) {
                        std::vector<BYTE> capabilities(static_cast<size_t>(capabilitySize));
                        for (int index = 0; index < count; ++index) {
                            AM_MEDIA_TYPE* mediaType = nullptr;
                            if (FAILED(streamConfig->GetStreamCaps(index, &mediaType,
                                                                   capabilities.data())))
                                continue;

                            if (mediaType->pbFormat != nullptr &&
                                (mediaType->formattype == FORMAT_VideoInfo ||
                                 mediaType->formattype == videoInfo2Format)) {
                                const BITMAPINFOHEADER* bitmap = nullptr;
                                REFERENCE_TIME frameInterval = 0;
                                if (mediaType->formattype == FORMAT_VideoInfo) {
                                    const auto* info = reinterpret_cast<const VIDEOINFOHEADER*>(
                                        mediaType->pbFormat);
                                    bitmap = &info->bmiHeader;
                                    frameInterval = info->AvgTimePerFrame;
                                } else {
                                    const auto* info = reinterpret_cast<const VIDEOINFOHEADER2*>(
                                        mediaType->pbFormat);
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
                                    width <= UINT16_MAX && height <= UINT16_MAX &&
                                    fps <= UINT16_MAX) {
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

        std::sort(modes.begin(), modes.end(), [](const CameraMode& left, const CameraMode& right) {
            return std::tie(left.width, left.height, left.framerate, left.format) <
                   std::tie(right.width, right.height, right.framerate, right.format);
        });
        modes.erase(std::unique(modes.begin(), modes.end(),
                                [](const CameraMode& left, const CameraMode& right) {
                                    return left.width == right.width &&
                                           left.height == right.height &&
                                           left.framerate == right.framerate &&
                                           left.format == right.format;
                                }),
                    modes.end());
        if (modes.size() > 255) modes.resize(255);
        return modes;
    }
}  // namespace

namespace platform {
    std::string getName() {
        return "Windows";
    }

    std::vector<std::string> getAvailableSerialDevices() {
        HKEY rawKey = nullptr;
        const LSTATUS opened = RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DEVICEMAP\\SERIALCOMM",
                                             0, KEY_QUERY_VALUE, &rawKey);
        if (opened == ERROR_FILE_NOT_FOUND) return {};
        if (opened != ERROR_SUCCESS)
            throw std::runtime_error("Unable to enumerate serial ports: " + std::to_string(opened));
        const std::unique_ptr<std::remove_pointer_t<HKEY>, decltype(&RegCloseKey)> key(rawKey,
                                                                                       RegCloseKey);
        DWORD maxName = 0, maxData = 0;
        const LSTATUS info =
            RegQueryInfoKeyW(key.get(), nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                             nullptr, &maxName, &maxData, nullptr, nullptr);
        if (info != ERROR_SUCCESS)
            throw std::runtime_error("Unable to query serial ports: " + std::to_string(info));
        std::vector<std::string> result;
        for (DWORD index = 0;; ++index) {
            std::vector<wchar_t> name(static_cast<size_t>(maxName) + 1);
            std::vector<wchar_t> value(static_cast<size_t>(maxData) / sizeof(wchar_t) + 2, L'\0');
            DWORD nameLength = static_cast<DWORD>(name.size());
            DWORD valueSize = static_cast<DWORD>(value.size() * sizeof(wchar_t));
            DWORD type = 0;
            const LSTATUS status =
                RegEnumValueW(key.get(), index, name.data(), &nameLength, nullptr, &type,
                              reinterpret_cast<BYTE*>(value.data()), &valueSize);
            if (status == ERROR_NO_MORE_ITEMS) break;
            if (status != ERROR_SUCCESS)
                throw std::runtime_error("Unable to enumerate serial port: " +
                                         std::to_string(status));
            if (type == REG_SZ) {
                const std::string port = toUtf8(value.data());
                if (!port.empty()) result.push_back(port);
            }
        }
        std::sort(result.begin(), result.end());
        result.erase(std::unique(result.begin(), result.end()), result.end());
        return result;
    }

    std::vector<CameraDevice> getAvailableCameras() {
        std::vector<CameraDevice> devices;

        ComInitialization com;
        ICreateDevEnum* deviceEnumerator = nullptr;
        if (FAILED(CoCreateInstance(CLSID_SystemDeviceEnum, nullptr, CLSCTX_INPROC_SERVER,
                                    IID_ICreateDevEnum,
                                    reinterpret_cast<void**>(&deviceEnumerator))))
            throw std::runtime_error("Unable to enumerate Windows video devices");

        IEnumMoniker* monikers = nullptr;
        const HRESULT enumerateResult =
            deviceEnumerator->CreateClassEnumerator(CLSID_VideoInputDeviceCategory, &monikers, 0);
        deviceEnumerator->Release();
        if (enumerateResult != S_OK || monikers == nullptr) return devices;

        IMoniker* moniker = nullptr;
        int index = 0;
        while (monikers->Next(1, &moniker, nullptr) == S_OK) {
            std::string name;
            std::string devicePath;
            IPropertyBag* properties = nullptr;
            if (SUCCEEDED(moniker->BindToStorage(nullptr, nullptr, IID_IPropertyBag,
                                                 reinterpret_cast<void**>(&properties)))) {
                VARIANT value;
                VariantInit(&value);
                if (SUCCEEDED(properties->Read(L"FriendlyName", &value, nullptr)) &&
                    value.vt == VT_BSTR)
                    name = toUtf8(value.bstrVal);
                VariantClear(&value);

                VariantInit(&value);
                if (SUCCEEDED(properties->Read(L"DevicePath", &value, nullptr)) &&
                    value.vt == VT_BSTR)
                    devicePath = toUtf8(value.bstrVal);
                VariantClear(&value);
                properties->Release();
            }

            if (devicePath.empty()) {
                LPOLESTR displayName = nullptr;
                if (SUCCEEDED(moniker->GetDisplayName(nullptr, nullptr, &displayName))) {
                    devicePath = toUtf8(displayName);
                    CoTaskMemFree(displayName);
                }
            }
            if (name.empty()) name = "Video camera " + std::to_string(index + 1);
            if (devicePath.empty()) devicePath = name + ":" + std::to_string(index);

            std::vector<CameraMode> modes = enumerateModes(moniker);
            const auto ranges = cameraControlRanges(moniker);
            if (modes.empty()) {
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
                .controlRanges = ranges,
            });
            moniker->Release();
            ++index;
        }
        monikers->Release();
        return devices;
    }

    cv::VideoCapture createVideoCapture(const CameraSettings& settings) {
        auto logger = Logger::get("Platform");
        logger->debug(
            "Creating VideoCapture for camera '{}' ({}) with settings: width={}, height={}, "
            "autoExposure={}, exposure={}, backlightCompensation={}, brightness={}, gain={}",
            settings.device.name, settings.device.path, settings.getMode().width,
            settings.getMode().height, settings.autoExposure, settings.exposure,
            static_cast<uint8_t>(settings.backlightCompensation), settings.brightness,
            settings.gain);

        cv::VideoCapture cap = cv::VideoCapture(std::stoi(settings.device.path), cv::CAP_DSHOW);

        switch (settings.getMode().format) {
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

        applyAutoExposure(cap, settings.autoExposure, settings.exposure);
        logger->trace("Setting BACKLIGHT to {}",
                      static_cast<double>(settings.backlightCompensation));
        cap.set(cv::CAP_PROP_BACKLIGHT, static_cast<double>(settings.backlightCompensation));
        logger->trace("Setting BRIGHTNESS to {}", settings.brightness);
        cap.set(cv::CAP_PROP_BRIGHTNESS, settings.brightness);
        logger->trace("Setting GAIN to {}", settings.gain);
        cap.set(cv::CAP_PROP_GAIN, settings.gain);

        return cap;
    }

    bool applyCameraSettings(cv::VideoCapture& capture, const CameraSettings& current,
                             const CameraSettings& updated) {
        bool applied = true;
        const auto set = [&capture, &applied](int property, double value) {
            if (!capture.set(property, value)) applied = false;
        };

        if (current.autoExposure != updated.autoExposure)
            applied = applyAutoExposure(capture, updated.autoExposure, updated.exposure) && applied;
        if (!updated.autoExposure &&
            (!current.autoExposure && current.exposure != updated.exposure))
            set(cv::CAP_PROP_EXPOSURE, updated.exposure);
        if (current.backlightCompensation != updated.backlightCompensation)
            set(cv::CAP_PROP_BACKLIGHT, static_cast<double>(updated.backlightCompensation));
        if (current.brightness != updated.brightness)
            set(cv::CAP_PROP_BRIGHTNESS, updated.brightness);
        if (current.gain != updated.gain) set(cv::CAP_PROP_GAIN, updated.gain);
        return applied;
    }

    bool applyAutoExposure(cv::VideoCapture& capture, bool enabled, int32_t exposure) {
        bool ok = capture.set(cv::CAP_PROP_AUTO_EXPOSURE, enabled ? 0.75 : 0.25);
        if (!enabled && ok) ok = capture.set(cv::CAP_PROP_EXPOSURE, exposure);
        return ok;
    }

    bool isRadioSwitchEnabled() {
        // Windows doesn't have a radio switch
        return false;
    }

    void setupAccessPoint() {
        // unimplemented
        auto logger = Logger::get("Platform");
        logger->warn("setupAccessPoint is not implemented on Windows");
    }

    void enableRadio() {
        // unimplemented
        auto logger = Logger::get("Platform");
        logger->warn("enableRadio is not implemented on Windows");
    }

    void disableRadio() {
        // unimplemented
        auto logger = Logger::get("Platform");
        logger->warn("disableRadio is not implemented on Windows");
    }
}  // namespace platform