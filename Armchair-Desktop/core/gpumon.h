// Keeps the last few readings of the graphics card's clock and power state, so a hitch in the log can say what the card was doing
// (gpumon.py). An AMD card is read from its status files in /sys/class/drm; an NVIDIA card from one streaming `nvidia-smi`. With
// neither, nothing is started.
#pragma once
#include <atomic>
#include <chrono>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include <algorithm>
#include <csignal>
#include "platform.h"
#ifndef _WIN32
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace arm {
namespace gpu {

inline const char* FIELDS =
    "pstate,clocks.gr,clocks.max.gr,clocks.mem,power.draw,utilization.gpu,temperature.gpu,clocks_throttle_reasons.active";
inline const std::vector<std::string> LABELS = {"pstate",
                                                "gpu MHz",
                                                "max MHz",
                                                "mem MHz",
                                                "W",
                                                "busy %",
                                                "\xC2\xB0"
                                                "C",
                                                "throttle"};
constexpr size_t KEEP = 8;
using Reading = std::map<std::string, std::string>;

inline std::string strip(const std::string& s) {
    auto sp = [](char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v'; };
    size_t a = 0, b = s.size();
    while (a < b && sp(s[a])) a++;
    while (b > a && sp(s[b - 1])) b--;
    return s.substr(a, b - a);
}
inline std::string remove_all(std::string s, const std::string& w) {
    size_t p;
    while ((p = s.find(w)) != std::string::npos) s.erase(p, w.size());
    return s;
}

// One csv line from nvidia-smi into {label: value}; nullopt when it is not a reading.
inline std::optional<Reading> parse(const std::string& line) {
    std::vector<std::string> parts;
    std::string cur;
    std::string t = strip(line);
    for (char c : t) {
        if (c == ',') {
            parts.push_back(strip(cur));
            cur.clear();
        } else
            cur += c;
    }
    parts.push_back(strip(cur));
    if (parts.size() != LABELS.size() || parts[0].compare(0, 1, "P") != 0) return std::nullopt;
    Reading out;
    for (size_t i = 0; i < LABELS.size(); i++) out[LABELS[i]] = parts[i];
    for (const char* k : {"gpu MHz", "max MHz", "mem MHz"}) out[k] = remove_all(out[k], " MHz");
    out["W"] = remove_all(out["W"], " W");
    out["busy %"] = remove_all(out["busy %"], " %");
    return out;
}
inline std::string describe(const Reading& r, double age) {
    const std::string& thr = r.at("throttle");
    std::string note = (thr == "0x0000000000000000" || thr == "Not Active" || thr.empty()) ? "" : " throttle " + thr;
    char b[32];
    std::snprintf(b, sizeof b, "%.1fs before: ", age);
    return std::string(b) + r.at("pstate") + " " + r.at("gpu MHz") + "/" + r.at("max MHz") + " MHz, " + r.at("W") + " W, busy " +
           r.at("busy %") + "%, " +
           r.at("\xC2\xB0"
                "C") +
           "\xC2\xB0"
           "C" +
           note;
}
inline std::string read_all(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return "";
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}
inline std::string first_line(const std::string& path) {
    return strip(read_all(path));
}
inline bool all_digits(const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; });
}

// (current, highest) MHz from an amdgpu pp_dpm_* table: lines like '1: 1200Mhz *', the star marks the one in use.
inline std::pair<std::string, std::string> active_mhz(const std::string& text) {
    std::string cur;
    long long top = 0;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        std::string l2 = line;
        for (auto& c : l2)
            if (c == ':') c = ' ';
        std::istringstream ws(l2);
        std::vector<std::string> parts;
        std::string w;
        while (ws >> w) parts.push_back(w);
        if (parts.size() >= 2) {
            std::string low = parts[1];
            for (auto& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (low.size() >= 3 && low.compare(low.size() - 3, 3, "mhz") == 0) {
                std::string mhz = parts[1].substr(0, parts[1].size() - 3);
                if (all_digits(mhz)) {
                    top = std::max(top, std::stoll(mhz));
                    std::string r = line;
                    while (!r.empty() && (r.back() == ' ' || r.back() == '\t' || r.back() == '\r' || r.back() == '\n'))
                        r.pop_back();
                    if (!r.empty() && r.back() == '*') cur = mhz;
                }
            }
        }
    }
    return {cur, top ? std::to_string(top) : ""};
}
inline std::optional<Reading> amd_reading(const std::string& dev) {
    namespace fs = std::filesystem;
    std::string busy = first_line(dev + "/gpu_busy_percent");
    if (busy.empty()) return std::nullopt;
    auto [cur, top] = active_mhz(read_all(dev + "/pp_dpm_sclk"));
    auto mem = active_mhz(read_all(dev + "/pp_dpm_mclk")).first;
    std::string watts, temp;
    std::error_code ec;
    std::vector<std::string> hw;
    for (const auto& d : fs::directory_iterator(dev + "/hwmon", ec))
        if (d.path().filename().string().compare(0, 5, "hwmon") == 0) hw.push_back(d.path().string());
    std::sort(hw.begin(), hw.end());
    if (!hw.empty()) {
        const std::string& h = hw[0];
        std::string p = first_line(h + "/power1_average");
        if (p.empty()) p = first_line(h + "/power1_input");
        std::string t = first_line(h + "/temp1_input");
        char b[32];
        if (all_digits(p)) {
            std::snprintf(b, sizeof b, "%.1f", std::stoll(p) / 1e6);
            watts = b;
        }
        if (all_digits(t)) {
            std::snprintf(b, sizeof b, "%.0f", std::stoll(t) / 1000.0);
            temp = b;
        }
    }
    std::string level = first_line(dev + "/power_dpm_force_performance_level");
    Reading r;
    r["pstate"] = "level " + (level.empty() ? "?" : level);
    r["gpu MHz"] = cur.empty() ? "?" : cur;
    r["max MHz"] = top.empty() ? "?" : top;
    r["mem MHz"] = mem.empty() ? "?" : mem;
    r["W"] = watts.empty() ? "?" : watts;
    r["busy %"] = busy;
    r["\xC2\xB0"
      "C"] = temp.empty() ? "?" : temp;
    r["throttle"] = "0x0";
    return r;
}
// The directory of the first amdgpu card that reports its load ("" when there is none).
inline std::string find_amd(const std::string& root = "/sys/class/drm") {
    namespace fs = std::filesystem;
    std::error_code ec;
    std::vector<std::string> cards;
    for (const auto& d : fs::directory_iterator(root, ec)) {
        std::string n = d.path().filename().string();
        if (n.size() > 4 && n.compare(0, 4, "card") == 0 &&
            std::all_of(n.begin() + 4, n.end(), [](char c) { return c >= '0' && c <= '9'; }))
            cards.push_back(d.path().string() + "/device");
    }
    std::sort(cards.begin(), cards.end());
    for (const auto& c : cards)
        if (fs::exists(c + "/gpu_busy_percent", ec)) return c;
    return "";
}
inline bool on_path(const std::string& tool) {
    const char* p = std::getenv("PATH");
    if (!p) return false;
    std::string path = p, d;
    std::istringstream in(path);
    while (std::getline(in, d, plat::PATH_LIST_SEP))
        if (!d.empty() && plat::can(d + "/" + tool, 'x')) return true;
    return false;
}

class GpuMonitor {
public:
    explicit GpuMonitor(std::string amd_dir = std::string("\x01")) { amd_ = amd_dir == "\x01" ? find_amd() : amd_dir; }
    ~GpuMonitor() { stop(); }
    bool start() {
        if (running_) return true;
        if (!amd_.empty()) {
            running_ = true;
            th_ = std::thread([this] { poll_amd(); });
            return true;
        }
#ifdef _WIN32
        return false;  // the clock/power log line is a Linux diagnostic: nothing is started on Windows
#else
        if (!on_path("nvidia-smi")) return false;
        int fds[2];
        if (pipe(fds) != 0) return false;
        std::string q = std::string("--query-gpu=") + FIELDS;
        pid_ = fork();
        if (pid_ < 0) {
            close(fds[0]);
            close(fds[1]);
            pid_ = -1;
            return false;
        }
        if (pid_ == 0) {
            dup2(fds[1], 1);
            close(fds[0]);
            close(fds[1]);
            int nul = open("/dev/null", O_RDWR);
            if (nul >= 0) {
                dup2(nul, 0);
                dup2(nul, 2);
            }
            execlp("nvidia-smi", "nvidia-smi", q.c_str(), "--format=csv,noheader", "-lms", "500", static_cast<char*>(nullptr));
            _exit(127);
        }
        close(fds[1]);
        fd_ = fds[0];
        running_ = true;
        th_ = std::thread([this] { read(); });
        return true;
#endif
    }
    void feed(const std::string& line) {
        if (auto r = parse(line)) add(*r);
    }
    // The last readings, newest first, as one log line ("" when there are none).
    std::string summary(size_t n = 4) const {
        std::lock_guard<std::mutex> g(m_);
        double now = clock();
        std::string out;
        size_t cnt = 0;
        for (auto it = recent_.rbegin(); it != recent_.rend() && cnt < n; ++it, ++cnt)
            out += (cnt ? "; " : "") + describe(it->second, now - it->first);
        return out;
    }
    void stop() {
        running_ = false;
#ifndef _WIN32
        if (pid_ > 0) kill(pid_, SIGTERM);
#endif
        if (th_.joinable()) th_.join();
#ifndef _WIN32
        if (fd_ >= 0) {
            close(fd_);
            fd_ = -1;
        }
        if (pid_ > 0) {
            waitpid(pid_, nullptr, 0);
            pid_ = -1;
        }
#endif
    }

private:
    std::string amd_;
    std::atomic<bool> running_{false};
    int fd_ = -1;
    int pid_ = -1;
    std::thread th_;
    mutable std::mutex m_;
    std::deque<std::pair<double, Reading>> recent_;
    static double clock() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
    void add(const Reading& r) {
        std::lock_guard<std::mutex> g(m_);
        recent_.push_back({clock(), r});
        while (recent_.size() > KEEP) recent_.pop_front();
    }
    void poll_amd() {
        while (running_) {
            if (auto r = amd_reading(amd_)) add(*r);
            for (int i = 0; i < 5 && running_; i++) std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
    void read() {
        std::string acc;
        char buf[1024];
        while (running_) {
#ifdef _WIN32
            long n = 0;
            (void)buf;
#else
            ssize_t n = ::read(fd_, buf, sizeof buf);
#endif
            if (n <= 0) break;  // nvidia-smi ended or was stopped
            acc.append(buf, static_cast<size_t>(n));
            size_t nl;
            while ((nl = acc.find('\n')) != std::string::npos) {
                feed(acc.substr(0, nl));
                acc.erase(0, nl + 1);
            }
        }
    }
};

}  // namespace gpu
}  // namespace arm
