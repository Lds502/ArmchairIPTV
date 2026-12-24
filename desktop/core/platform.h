// The few operating-system differences the core needs, in one place (Windows next to Linux and macOS).
// Nothing here changes what happens on Linux: each helper is the plain POSIX call there.
#pragma once
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <io.h>
#include <windows.h>
#include <psapi.h>
#include "win_undef.h"
// time_t to broken-down time: the Windows runtime has the same functions with the arguments the other way round.
namespace arm::plat {
inline std::tm* localtime_safe(const std::time_t* t, std::tm* r) {
    return localtime_s(r, t) == 0 ? r : nullptr;
}
inline std::tm* gmtime_safe(const std::time_t* t, std::tm* r) {
    return gmtime_s(r, t) == 0 ? r : nullptr;
}
}
#ifndef localtime_r
#define localtime_r(t, r) ::arm::plat::localtime_safe((t), (r))
#endif
#ifndef gmtime_r
#define gmtime_r(t, r) ::arm::plat::gmtime_safe((t), (r))
#endif
#else
#include <unistd.h>
#endif

namespace arm::plat {

constexpr char PATH_LIST_SEP =
#ifdef _WIN32
    ';';
#else
    ':';
#endif

inline void set_env(const char* name, const char* value) {
#ifdef _WIN32
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}

// A file's address for the screens: file:///home/x/a.png on Linux, file:///C:/Users/x/a.png on Windows (the drive letter needs
// the third slash). A path as the person reads it: backslashes on Windows (the code keeps forward slashes inside, which Windows
// accepts), unchanged elsewhere.
inline std::string native_path(std::string p) {
#ifdef _WIN32
    for (auto& c : p)
        if (c == '/') c = '\\';
#endif
    return p;
}
inline std::string file_url(std::string p) {
#ifdef _WIN32
    for (auto& c : p)
        if (c == '\\') c = '/';
    if (!p.empty() && p[0] != '/') return "file:///" + p;
#endif
    return "file://" + p;
}

// "Can this path be read / written / run?" (mode: 'r', 'w' or 'x'). Windows has no execute bit: a file that exists counts as
// runnable.
inline bool can(const std::string& path, char mode) {
#ifdef _WIN32
    if (mode == 'x') {  // a program: the name may be given without .exe
        for (const char* ext : {"", ".exe", ".cmd", ".bat"})
            if (_access((path + ext).c_str(), 0) == 0) return true;
        return false;
    }
    return _access(path.c_str(), mode == 'w' ? 2 : 4) == 0;
#else
    return ::access(path.c_str(), mode == 'w' ? W_OK : mode == 'r' ? R_OK : X_OK) == 0;
#endif
}

// The user's own folder: $HOME on Linux, the profile folder on Windows.
inline std::string home_env() {  // "" when the system does not say
#ifdef _WIN32
    const char* p = std::getenv("USERPROFILE");
    if (p && *p) return p;
    const char* d = std::getenv("HOMEDRIVE");
    const char* h = std::getenv("HOMEPATH");
    if (d && h) return std::string(d) + h;
#endif
    const char* h2 = std::getenv("HOME");
    return h2 && *h2 ? h2 : "";
}
inline std::string home() {
    std::string h = home_env();
    return h.empty() ? "." : h;
}

// The user's CPU time in this thread, in milliseconds (the rewrite-rule time limit).
inline double thread_cpu_ms() {
#ifdef _WIN32
    FILETIME c, e, k, u;
    if (!GetThreadTimes(GetCurrentThread(), &c, &e, &k, &u)) return 0;
    unsigned long long t = (static_cast<unsigned long long>(u.dwHighDateTime) << 32) | u.dwLowDateTime;  // 100 ns units
    return static_cast<double>(t) / 10000.0;
#else
    timespec ts;
    return clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) == 0 ? ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6 : 0;
#endif
}

// Total memory of the computer in megabytes (0 when it cannot be read).
inline long long total_memory_mb() {
#ifdef _WIN32
    MEMORYSTATUSEX m;
    m.dwLength = sizeof m;
    return GlobalMemoryStatusEx(&m) ? static_cast<long long>(m.ullTotalPhys / (1024 * 1024)) : 0;
#else
    return 0;
#endif
}

// What this program holds, in kilobytes: private memory (what it allocated itself) and the whole working set. False when unknown.
inline bool process_memory_kb(long long& priv_kb, long long& rss_kb) {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX c;
    c.cb = sizeof c;
    if (!GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&c), sizeof c)) return false;
    priv_kb = static_cast<long long>(c.PrivateUsage / 1024);
    rss_kb = static_cast<long long>(c.WorkingSetSize / 1024);
    return true;
#else
    (void)priv_kb;
    (void)rss_kb;
    return false;
#endif
}

}  // namespace arm::plat
