#include "device/platform.h"

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <sys/statvfs.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace platform
{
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

}
