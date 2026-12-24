// The few file operations the list cache needs, with Python's meanings (os.stat, os.utime, os.replace, os.unlink).
#pragma once
#include <sys/stat.h>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#ifdef _WIN32
#include <sys/utime.h>
#else
#include <fcntl.h>
#include <sys/time.h>
#endif

namespace arm::fsu {

inline std::optional<double> mtime(const std::string& path) {
#ifdef _WIN32
    struct _stat64 st;
    if (_stat64(path.c_str(), &st) != 0) return std::nullopt;
    return static_cast<double>(st.st_mtime);
#else
    struct stat st;
    if (stat(path.c_str(), &st) != 0) return std::nullopt;
    return static_cast<double>(st.st_mtim.tv_sec) + static_cast<double>(st.st_mtim.tv_nsec) / 1e9;
#endif
}
inline bool exists(const std::string& path) {
    std::error_code ec;
    return std::filesystem::exists(path, ec);
}
inline std::optional<std::string> read(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return std::nullopt;
    std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return s;
}
inline bool write(const std::string& path, const std::string& body) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(body.data(), static_cast<std::streamsize>(body.size()));
    f.flush();
    return static_cast<bool>(f);
}
inline bool set_mtime(const std::string& path, double t) {
#ifdef _WIN32
    struct __utimbuf64 u;
    u.actime = u.modtime = static_cast<__time64_t>(t);
    return _utime64(path.c_str(), &u) == 0;
#else
    struct timeval tv[2];
    tv[0].tv_sec = tv[1].tv_sec = static_cast<time_t>(t);
    tv[0].tv_usec = tv[1].tv_usec = static_cast<suseconds_t>((t - static_cast<double>(static_cast<time_t>(t))) * 1e6);
    return utimes(path.c_str(), tv) == 0;
#endif
}
inline bool replace(const std::string& from, const std::string& to) {
    std::error_code ec;
    std::filesystem::rename(from, to, ec);
    return !ec;
}
inline bool remove(const std::string& path) {
    std::error_code ec;
    return std::filesystem::remove(path, ec);
}
inline bool make_dirs(const std::string& path) {
    std::error_code ec;
    std::filesystem::create_directories(path, ec);
    return !ec;
}
inline std::string parent(const std::string& path) {
    return std::filesystem::path(path).parent_path().string();
}

}  // namespace arm::fsu
