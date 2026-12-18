#include "device/utils.h"

#include <stdexcept>
#include <system_error>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#elif defined(__linux__)
#include <unistd.h>
#include <limits.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#include <vector>
#endif

std::filesystem::path executable_directory()
{
#ifdef _WIN32

    wchar_t buffer[MAX_PATH];

    DWORD size = GetModuleFileNameW(
        nullptr, buffer, MAX_PATH);

    if (size == 0 || size == MAX_PATH)
        throw std::runtime_error("Cannot get executable path");

    return std::filesystem::path(buffer).parent_path();

#elif defined(__linux__)

    char buffer[PATH_MAX];

    ssize_t size = readlink(
        "/proc/self/exe", buffer, sizeof(buffer));

    if (size < 0 || static_cast<size_t>(size) >= sizeof(buffer))
        throw std::runtime_error("Cannot get executable path");

    return std::filesystem::path(std::string(buffer, size)).parent_path();

#elif defined(__APPLE__)

    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);

    std::vector<char> buffer(size);

    if (_NSGetExecutablePath(buffer.data(), &size) != 0)
        throw std::runtime_error("Cannot get executable path");

    return std::filesystem::weakly_canonical(
               std::filesystem::path(buffer.data()))
        .parent_path();

#else
#error Unsupported platform
#endif
}