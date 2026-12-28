// A soft spacebar "thock" for moving around the menus (port of uisounds.py, without Qt).
// The sound is made once as a small WAV file per volume; a program of the system (pw-play, paplay, aplay) plays it.
#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>
#ifndef _WIN32
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#ifndef _WIN32
extern char** environ;
#endif

namespace arm::uisounds {

constexpr int RATE = 44100;
constexpr double MIN_GAP = 0.04;  // seconds: a held key is a patter, not a buzz
inline const char* VERSION = "space4";
inline const std::vector<std::pair<std::string, double>>& volumes() {
    static const std::vector<std::pair<std::string, double>> v = {{"soft", 0.05}, {"normal", 0.12}, {"loud", 0.3}};
    return v;
}

// Python's random.Random(int seed): Mersenne Twister seeded with init_by_array([seed]); random() is genrand_res53
class PyRandom {
public:
    explicit PyRandom(uint32_t seed) {
        init_genrand(19650218u);
        uint32_t key[1] = {seed};
        size_t i = 1, j = 0, k = N > 1 ? N : 1;
        for (; k; k--) {
            mt_[i] = (mt_[i] ^ ((mt_[i - 1] ^ (mt_[i - 1] >> 30)) * 1664525u)) + key[j] + static_cast<uint32_t>(j);
            i++;
            j++;
            if (i >= N) {
                mt_[0] = mt_[N - 1];
                i = 1;
            }
            if (j >= 1) j = 0;
        }
        for (k = N - 1; k; k--) {
            mt_[i] = (mt_[i] ^ ((mt_[i - 1] ^ (mt_[i - 1] >> 30)) * 1566083941u)) - static_cast<uint32_t>(i);
            i++;
            if (i >= N) {
                mt_[0] = mt_[N - 1];
                i = 1;
            }
        }
        mt_[0] = 0x80000000u;
        idx_ = N;
    }
    double random() {
        uint32_t a = next() >> 5, b = next() >> 6;
        return (a * 67108864.0 + b) * (1.0 / 9007199254740992.0);
    }
    double uniform(double a, double b) { return a + (b - a) * random(); }

private:
    static constexpr size_t N = 624, M = 397;
    uint32_t mt_[N];
    size_t idx_ = N;
    void init_genrand(uint32_t s) {
        mt_[0] = s;
        for (size_t i = 1; i < N; i++) mt_[i] = 1812433253u * (mt_[i - 1] ^ (mt_[i - 1] >> 30)) + static_cast<uint32_t>(i);
    }
    uint32_t next() {
        if (idx_ >= N) {
            for (size_t k = 0; k < N; k++) {
                uint32_t y = (mt_[k] & 0x80000000u) | (mt_[(k + 1) % N] & 0x7fffffffu);
                mt_[k] = mt_[(k + M) % N] ^ (y >> 1) ^ ((y & 1u) ? 0x9908b0dfu : 0u);
            }
            idx_ = 0;
        }
        uint32_t y = mt_[idx_++];
        y ^= y >> 11;
        y ^= (y << 7) & 0x9d2c5680u;
        y ^= (y << 15) & 0xefc60000u;
        y ^= y >> 18;
        return y;
    }
};

// A spacebar: a short, dry "tock": the case ringing for a few milliseconds at a few pitches and a dull knock of filtered noise
inline std::vector<int> make_thock(int ms = 45, int seed = 3) {
    PyRandom rnd(static_cast<uint32_t>(seed));
    int n = static_cast<int>(RATE * ms / 1000);
    struct Mode {
        double hz, amp, tau;
    };
    const Mode modes[] = {{330.0, 0.5, 7.0}, {560.0, 0.6, 6.0}, {880.0, 0.45, 5.0}, {1400.0, 0.25, 3.5}};
    std::vector<int> out;
    double lp = 0.0, smooth = 0.0;
    const double PI = 3.141592653589793;
    for (int i = 0; i < n; i++) {
        double t = static_cast<double>(i) / RATE;
        lp += 0.16 * (rnd.uniform(-1.0, 1.0) - lp);
        double v = 1.5 * lp * 4.0 * std::exp(-t * 1000 / 4.5);
        for (const auto& m : modes)
            v += m.amp * std::sin(2 * PI * m.hz * t * (1.0 + 0.04 * std::exp(-t * 90))) * std::exp(-t * 1000 / m.tau);
        v *= std::min(1.0, t / 0.0006);
        v *= i < n - 300 ? 1.0 : static_cast<double>(n - i) / 300;
        smooth += 0.55 * (v - smooth);
        out.push_back(static_cast<int>(std::max(-1.0, std::min(1.0, smooth)) * 32767));
    }
    return out;
}

inline std::string wav_bytes(std::vector<int> samples, double level = 0.8) {
    int peak = 0;
    for (int x : samples) peak = std::max(peak, std::abs(x));
    if (peak)
        for (int& x : samples) x = static_cast<int>(x * level * 32767 / peak);
    std::string d;
    d.reserve(samples.size() * 2);
    for (int s : samples) {
        int16_t v = static_cast<int16_t>(s);
        d.push_back(static_cast<char>(v & 0xff));
        d.push_back(static_cast<char>((v >> 8) & 0xff));
    }
    auto le32 = [](uint32_t v) {
        std::string s;
        for (int i = 0; i < 4; i++) s.push_back(static_cast<char>((v >> (8 * i)) & 0xff));
        return s;
    };
    auto le16 = [](uint16_t v) {
        std::string s;
        s.push_back(static_cast<char>(v & 0xff));
        s.push_back(static_cast<char>(v >> 8));
        return s;
    };
    std::string h = "RIFF" + le32(static_cast<uint32_t>(36 + d.size())) + "WAVE" + "fmt " + le32(16) + le16(1) + le16(1) +
                    le32(RATE) + le32(RATE * 2) + le16(2) + le16(16) + "data" + le32(static_cast<uint32_t>(d.size()));
    return h + d;
}

// One file per volume in `folder`: the volume is in the file, so any player agrees. Empty map when the folder cannot be written.
inline std::map<std::string, std::string> make_all(const std::string& folder) {
    std::map<std::string, std::string> paths;
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    std::vector<int> samples;
    for (const auto& [vol, level] : volumes()) {
        std::string p = folder + "/" + VERSION + "_" + vol + ".wav";
        if (!std::filesystem::exists(p)) {
            if (samples.empty()) samples = make_thock();
            std::ofstream f(p, std::ios::binary);
            if (!f) return {};
            std::string b = wav_bytes(samples, level);
            f.write(b.data(), static_cast<std::streamsize>(b.size()));
            if (!f) return {};
        }
        paths[vol] = p;
    }
    return paths;
}

// "move", "select", "back" or "" for a Qt key code
inline std::string kind_of(int key) {
    switch (key) {
    case 0x01000013:
    case 0x01000015:
    case 0x01000012:
    case 0x01000014:
    case 0x01000016:
    case 0x01000017: return "move";  // Up Down Left Right PageUp PageDown
    case 0x01000004:
    case 0x01000005:
    case 0x01010000: return "select";  // Return Enter Select
    case 0x01000000:
    case 0x01000061: return "back";  // Escape Back
    default: return "";
    }
}

class Gate {  // not more often than MIN_GAP
public:
    bool ok() {
        double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        if (now - last_ < MIN_GAP) return false;
        last_ = now;
        return true;
    }

private:
    double last_ = -1.0;
};

#ifndef _WIN32
inline std::vector<std::string> find_player() {  // what can play a WAV from a command line, best first
    const std::vector<std::pair<std::string, std::vector<std::string>>> players = {
        {"pw-play", {}}, {"paplay", {}}, {"aplay", {"-q"}}};
    const char* path = std::getenv("PATH");
    std::string P = path ? path : "/usr/bin:/bin";
    for (const auto& [name, extra] : players) {
        size_t at = 0;
        while (at <= P.size()) {
            size_t e = P.find(':', at);
            if (e == std::string::npos) e = P.size();
            std::string full = P.substr(at, e - at) + "/" + name;
            if (!P.substr(at, e - at).empty() && access(full.c_str(), X_OK) == 0) {
                std::vector<std::string> c = {full};
                c.insert(c.end(), extra.begin(), extra.end());
                return c;
            }
            at = e + 1;
        }
    }
    return {};
}

class CommandPlayer {  // plays a file by starting a player program for it, a few at once at most
public:
    explicit CommandPlayer(std::vector<std::string> cmd) : cmd_(std::move(cmd)) {}
    bool play(const std::string& path) {
        reap();
        if (pids_.size() >= MAX) return false;
        // posix_spawn, not fork: a fork copies the memory map of the whole program (tens of milliseconds for a big one) on the
        // window's own thread
        if (env_.empty()) {
            static const char* drop[] = {"LD_LIBRARY_PATH=", "LD_PRELOAD=", "PYTHONHOME=", "PYTHONPATH=",
                                         "QT_PLUGIN_PATH="};  // the system's programs load the system's libraries
            for (char** e = environ; e && *e; ++e) {
                bool skip = false;
                for (const char* d : drop)
                    if (std::strncmp(*e, d, std::strlen(d)) == 0) skip = true;
                if (!skip) env_.push_back(*e);
            }
            env_.push_back(nullptr);
        }
        posix_spawn_file_actions_t fa;
        posix_spawnattr_t at;
        posix_spawn_file_actions_init(&fa);
        posix_spawnattr_init(&at);
        for (int fd = 0; fd < 3; fd++) posix_spawn_file_actions_addopen(&fa, fd, "/dev/null", O_RDWR, 0);
#ifdef POSIX_SPAWN_SETSID
        posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSID);
#endif
        std::vector<char*> argv;
        for (auto& a : cmd_) argv.push_back(const_cast<char*>(a.c_str()));
        argv.push_back(const_cast<char*>(path.c_str()));
        argv.push_back(nullptr);
        pid_t pid = 0;
        int rc = posix_spawn(&pid, argv[0], &fa, &at, argv.data(), env_.data());
        posix_spawn_file_actions_destroy(&fa);
        posix_spawnattr_destroy(&at);
        if (rc != 0) return false;
        pids_.push_back(pid);
        return true;
    }
    ~CommandPlayer() { reap(); }

private:
    static constexpr size_t MAX = 6;
    std::vector<std::string> cmd_;
    std::vector<pid_t> pids_;
    std::vector<char*> env_;
    static int open_null() { return ::open("/dev/null", 2); }
    void reap() {
        pids_.erase(std::remove_if(pids_.begin(), pids_.end(),
                                   [](pid_t p) {
                                       int st;
                                       return waitpid(p, &st, WNOHANG) != 0;
                                   }),
                    pids_.end());
    }
};
#endif

}  // namespace arm::uisounds
