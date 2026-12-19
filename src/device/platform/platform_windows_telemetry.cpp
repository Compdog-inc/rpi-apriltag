#include "device/platform.h"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <winreg.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <vector>

#include "WindowsUtf8.h"

namespace
{
    using windows_platform_detail::toUtf8;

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

}

namespace platform
{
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

}
