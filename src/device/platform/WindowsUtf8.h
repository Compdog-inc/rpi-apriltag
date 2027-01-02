#pragma once

#include <windows.h>

#include <string>

namespace windows_platform_detail {
    inline std::string toUtf8(const wchar_t* value) {
        if (value == nullptr) return {};
        const int length = WideCharToMultiByte(CP_UTF8, 0, value, -1, nullptr, 0, nullptr, nullptr);
        if (length <= 1) return {};
        std::string result(static_cast<size_t>(length), '\0');
        WideCharToMultiByte(CP_UTF8, 0, value, -1, result.data(), length, nullptr, nullptr);
        result.pop_back();
        return result;
    }
}  // namespace windows_platform_detail
