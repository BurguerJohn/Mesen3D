#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <string>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace m3d {
// Paths stay in UTF-16. Numeric switches accept complete decimal values only.
struct Environment {
    static std::wstring path(const wchar_t* key) {
        DWORD needed = GetEnvironmentVariableW(key, nullptr, 0);
        if (!needed || needed > 32768)
            return {};
        std::wstring result(needed, L'\0');
        DWORD count = GetEnvironmentVariableW(key, result.data(), needed);
        if (!count || count >= needed)
            return {};
        result.resize(count);
        return result;
    }
    static int integer(const char* key, int fallback = 0) noexcept {
        char digits[32]{};
        const DWORD count = GetEnvironmentVariableA(key, digits, sizeof(digits));
        if (!count || count >= sizeof(digits))
            return fallback;
        int value{};
        auto parsed = std::from_chars(digits, digits + count, value);
        return parsed.ec == std::errc{} && parsed.ptr == digits + count ? value : fallback;
    }
    static std::filesystem::path root() {
        auto folder = path(L"M3D_ASSET_ROOT");
        if (folder.empty())
            throw std::runtime_error("Missing M3D_ASSET_ROOT");
        return folder;
    }
    static bool development() noexcept {
        char value[3]{};
        return GetEnvironmentVariableA("M3D_DEV_RELOAD", value, sizeof(value)) == 1 && value[0] == '1';
    }
};
inline void diagnostic(std::string_view message) noexcept {
    try {
        auto path = Environment::path(L"M3D_DEV_LOG");
        std::ofstream output(path.empty() ? std::filesystem::path("renderer.log")
                                          : std::filesystem::path(path),
                             std::ios::app);
        output << message << '\n';
    } catch (...) {
    }
}
inline std::vector<uint8_t> readFile(const std::filesystem::path& path, size_t maximum = 300000000) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    auto length = input.tellg();
    if (length <= 0 || size_t(length) > maximum)
        throw std::runtime_error("Invalid file " + path.filename().u8string());
    std::vector<uint8_t> bytes(size_t(length), 0);
    input.seekg(0);
    if (!input.read(reinterpret_cast<char*>(bytes.data()), length))
        throw std::runtime_error("Incomplete file " + path.filename().u8string());
    return bytes;
}
} // namespace m3d
