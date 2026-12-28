// The log (armchair.py's log_line, report): a line with the time, the login taken out, appended to one file. Never throws.
#pragma once
#include <atomic>
#include <chrono>
#include <cstdio>
#if defined(__GLIBC__)
#include <malloc.h>
#endif
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include "catalog_logic.h"

namespace arm {

inline std::string home_dir() {
    return plat::home();
}
// ~/.cache on Linux (XDG_CACHE_HOME when set), %LOCALAPPDATA% on Windows
inline std::string cache_root() {
#ifdef _WIN32
    const char* l = std::getenv("LOCALAPPDATA");
    return l ? l : home_dir() + "\\AppData\\Local";
#else
    const char* x = std::getenv("XDG_CACHE_HOME");
    return x && *x ? x : home_dir() + "/.cache";
#endif
}
inline std::string config_root() {
#ifdef _WIN32
    const char* a = std::getenv("APPDATA");
    return a ? a : home_dir() + "\\AppData\\Roaming";
#else
    const char* x = std::getenv("XDG_CONFIG_HOME");
    return x && *x ? x : home_dir() + "/.config";
#endif
}

// The one folder the app keeps its own files in: the log, pictures, guide and playlist caches, sounds, shaders. Qt's own caches
// land here too (they are named after the program, "armchairiptv"; Windows does not tell the two spellings apart).
inline std::string app_dir() {
#ifdef _WIN32
    return cache_root() + "/ArmchairIPTV";
#else
    return cache_root() + "/armchairiptv";
#endif
}
// Debug mode: the checks that only exist to find out why a stutter happened (the watcher for a held-up window, the picture and
// memory figures in the log, timing of every mpv call, timing the graphics chip on each picture). They cost a little all the
// time, so they are off unless asked for: start with --debug, or set ARMCHAIR_DEBUG=1, or put an empty file called "debug" in the
// app folder (for a program started from a menu or shortcut).
inline std::atomic<bool>& diagnostics_flag() {
    static std::atomic<bool> on{false};
    return on;
}
inline bool diagnostics() {
    return diagnostics_flag().load(std::memory_order_relaxed);
}
inline void init_diagnostics(bool asked) {
    const char* e = std::getenv("ARMCHAIR_DEBUG");
    std::error_code ec;
    bool on =
        asked || (e && *e && std::string(e) != "0") || std::filesystem::exists(std::filesystem::path(app_dir()) / "debug", ec);
    diagnostics_flag() = on;
}

// Earlier builds kept files in several places (<cache>/armchair, <cache>/armchair.log, <config>/armchair): move what is there
// into app_dir(). Nothing is overwritten, and an old folder is removed only once it is empty.
inline void move_old_app_files() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path now = app_dir();
    fs::create_directories(now, ec);
    auto sweep = [&](const fs::path& old) {
        if (!fs::is_directory(old, ec) || fs::equivalent(old, now, ec)) return;
        std::vector<fs::path> items;
        for (const auto& e : fs::directory_iterator(old, ec)) items.push_back(e.path());
        for (const auto& it : items) {
            fs::path to = now / it.filename();
            if (!fs::exists(to, ec)) fs::rename(it, to, ec);
        }
        fs::remove(old, ec);  // fails (and is left) when something stayed behind
    };
    sweep(fs::path(cache_root()) / "armchair");
    sweep(fs::path(config_root()) / "armchair");
    fs::path old_log = fs::path(cache_root()) / "armchair.log";
    if (fs::is_regular_file(old_log, ec) && !fs::exists(now / "armchair.log", ec)) fs::rename(old_log, now / "armchair.log", ec);
}

struct AppLog {
    std::string path;
    std::function<void(const std::string&)> notice;  // puts a line in the window
    std::function<void(const std::string&)> slow_sink;
    std::mutex m;
    static AppLog& get() {
        static AppLog a;
        return a;
    }
    AppLog() {
        const char* e = std::getenv("ARMCHAIR_LOG");
        path = e && *e ? e : (std::filesystem::path(app_dir()) / "armchair.log").string();
    }
};

// Append a line to the log; never raises. The login is removed.
inline void log_line(const std::string& text) {
    try {
        auto& L = AppLog::get();
        std::lock_guard<std::mutex> g(L.m);
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(L.path).parent_path(), ec);
        std::ofstream f(L.path, std::ios::app);
        time_t t = std::time(nullptr);
        std::tm tm{};
        localtime_r(&t, &tm);
        char b[16];
        std::strftime(b, sizeof b, "%H:%M:%S ", &tm);
        std::string s = scrub(text);
        while (!s.empty() && (s.back() == ' ' || s.back() == '\n' || s.back() == '\r' || s.back() == '\t')) s.pop_back();
        f << b << s << "\n";
    } catch (...) {
    }
}

// An error nobody handled: to the terminal, the log and the window.
inline void report(const std::string& where, const std::string& what) {
    std::string text = scrub(what);
    std::fprintf(stderr, "%s\n", text.c_str());
    log_line("[" + where + "]\n" + text);
    auto& L = AppLog::get();
    try {
        if (L.notice) L.notice(scrub("Error in " + where + ": " + what + "   (details: " + L.path + ")"));
    } catch (...) {
    }
}

// Run fn; report an exception instead of letting it reach Qt.
template <class F> void guarded(const char* where, F&& fn) {
    try {
        fn();
    } catch (const std::exception& e) {
        report(where, e.what());
    } catch (...) {
        report(where, "unknown error");
    }
}

// ---- memory: what the program holds, and giving freed memory back (the Python app's memreport) ----
// "anon 812 MB, rss 1020 MB": anonymous memory is what the program itself holds (not libraries or the graphics driver's mappings)
inline std::string mem_text() {
    long long anon = -1, rss = -1;
#ifdef _WIN32
    plat::process_memory_kb(anon, rss);
#endif
    std::ifstream f("/proc/self/smaps_rollup");
    std::string k;
    long long v;
    std::string line;
    while (std::getline(f, line)) {
        if (std::sscanf(line.c_str(), "Pss_Anon: %lld kB", &v) == 1)
            anon = v;
        else if (std::sscanf(line.c_str(), "Rss: %lld kB", &v) == 1)
            rss = v;
    }
    return "anon " + std::to_string(anon / 1024) + " MB, rss " + std::to_string(rss / 1024) + " MB";
}
// Memory the program freed (parsed lists, decoded pictures) goes back to the system: glibc keeps it in its arenas otherwise.
inline void give_memory_back() {
#if defined(__GLIBC__)
    malloc_trim(0);
#endif
}

}  // namespace arm
