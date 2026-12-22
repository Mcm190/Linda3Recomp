#pragma once
// Paths and environment as UTF-8 on both systems.
#include <cstdlib>
#include <filesystem>
#include <string>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace linda3 {

namespace fs = std::filesystem;

inline std::string utf8(const fs::path &p) {
    const std::u8string s = p.u8string();
    return {s.begin(), s.end()};
}
inline fs::path path(const std::string &s) { return fs::path(std::u8string(s.begin(), s.end())); }

#ifdef _WIN32
inline std::string env(const char *name) {
    const std::wstring n(name, name + std::char_traits<char>::length(name));
    const DWORD size = GetEnvironmentVariableW(n.c_str(), nullptr, 0);
    if (!size) return {};
    std::wstring v(size, L'\0');
    v.resize(GetEnvironmentVariableW(n.c_str(), v.data(), size));
    return utf8(v);
}
// Both the C library's copy, which getenv reads, and the one that a program started from here gets.
inline void set_env(const char *name, const std::string &value) { _wputenv_s(path(name).c_str(), path(value).c_str()); }
#else
inline std::string env(const char *name) {
    const char *v = std::getenv(name);
    return v ? v : "";
}
inline void set_env(const char *name, const std::string &value) { setenv(name, value.c_str(), 1); }
#endif

}  // namespace linda3
