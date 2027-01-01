// The "a new version is out" check, shared by the desktop app (and mirrored by the Android app): read GitHub's list of releases,
// say whether one is newer than the running version, find the file for this system, and check a download against the release's
// SHA256SUMS file. No network or Qt here: the caller fetches the text and downloads the file.
#pragma once
#include "json_value.h"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

namespace arm::update {

inline const char* RELEASES_URL = "https://api.github.com/repos/Lds502/ArmchairIPTV/releases?per_page=15";
inline const char* SUMS_NAME = "SHA256SUMS";

// "v0.9.2", "0.9.2" or "0.10" as numbers; false when there are none. Anything after the numbers ("-beta") is ignored.
inline bool parse_version(const std::string& s, std::vector<int>& out) {
    out.clear();
    size_t i = 0;
    while (i < s.size() && (s[i] == 'v' || s[i] == 'V' || s[i] == ' ')) i++;
    if (i >= s.size() || !std::isdigit(static_cast<unsigned char>(s[i]))) return false;
    while (i < s.size()) {
        if (!std::isdigit(static_cast<unsigned char>(s[i]))) break;
        long v = 0;
        while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i]))) {
            if (v < 100000000) v = v * 10 + (s[i] - '0');
            i++;
        }
        out.push_back(static_cast<int>(v));
        if (i < s.size() && s[i] == '.' && i + 1 < s.size() && std::isdigit(static_cast<unsigned char>(s[i + 1]))) i++;
        else break;
    }
    return !out.empty();
}

// -1, 0 or 1; a missing number counts as 0 (so 0.9 equals 0.9.0). False numbers (not a version) compare as older than anything.
inline int compare(const std::string& a, const std::string& b) {
    std::vector<int> x, y;
    bool ok_a = parse_version(a, x), ok_b = parse_version(b, y);
    if (!ok_a || !ok_b) return ok_a == ok_b ? 0 : (ok_a ? 1 : -1);
    size_t n = std::max(x.size(), y.size());
    x.resize(n, 0);
    y.resize(n, 0);
    for (size_t i = 0; i < n; i++)
        if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
    return 0;
}

struct Asset {
    std::string name, url;
    long long size = 0;
    bool ok() const { return !name.empty() && !url.empty(); }
};

struct Release {
    std::string tag, title, notes, page;  // page: the release's web page
    bool prerelease = false;
    std::vector<Asset> assets;
    const Asset* asset(const std::string& name) const {
        for (const auto& a : assets)
            if (a.name == name) return &a;
        return nullptr;
    }
};

// GitHub's /releases answer. Drafts (not visible without a login anyway) are left out. Empty when the text is not that.
inline std::vector<Release> parse_releases(const std::string& body) {
    std::vector<Release> out;
    auto j = Json::parse(body);
    if (!j || !j->is_array()) return out;
    for (const auto& r : j->items()) {
        if (!r.is_object()) continue;
        if (r.get("draft").boolean()) continue;
        Release x;
        x.tag = r.get_string("tag_name");
        x.title = r.get_string("name");
        x.notes = r.get_string("body");
        x.page = r.get_string("html_url");
        x.prerelease = r.get("prerelease").boolean();
        const Json* as = r.find("assets");
        if (as && as->is_array())
            for (const auto& a : as->items()) {
                if (!a.is_object()) continue;
                Asset s;
                s.name = a.get_string("name");
                s.url = a.get_string("browser_download_url");
                s.size = a.get("size").is_number() ? static_cast<long long>(a.get("size").integer()) : 0;
                if (s.ok()) x.assets.push_back(std::move(s));
            }
        if (!x.tag.empty()) out.push_back(std::move(x));
    }
    return out;
}

// The file a release carries for each system (the names the release workflow gives them).
inline bool matches_platform(const std::string& platform, const std::string& name) {
    auto ends = [&](const char* suffix) {
        size_t n = std::strlen(suffix);
        return name.size() >= n && name.compare(name.size() - n, n, suffix) == 0;
    };
    if (platform == "linux" || platform == "linux-x86_64") return name == "ArmchairIPTV-linux-x86_64.AppImage";
    if (platform == "linux-aarch64") return name == "ArmchairIPTV-linux-aarch64.AppImage";   // Raspberry Pi 4 and 5 with a 64-bit system
    if (platform == "windows") return name.compare(0, 13, "ArmchairIPTV-") == 0 && ends("-setup.exe");
    if (platform == "android") return name == "ArmchairIPTV-android.apk";
    return false;
}

// What to offer the user.
struct Offer {
    Release release;
    std::string version;  // "0.9.3"
    Asset file;           // the download for this system; empty when the release has none
    Asset sums;           // the SHA256SUMS file; empty when the release has none
    // Installing by itself needs both: a file for this system and a list of checksums to check it against.
    bool can_install() const { return file.ok() && sums.ok(); }
};

// The newest release that is newer than `current`; pre-releases count only when `prereleases` is set. Nothing when the running
// version is the newest (or the newest tag is not a version).
inline std::optional<Offer> pick(const std::vector<Release>& list, const std::string& current, const std::string& platform,
                                 bool prereleases) {
    const Release* best = nullptr;
    for (const auto& r : list) {
        if (r.prerelease && !prereleases) continue;
        std::vector<int> v;
        if (!parse_version(r.tag, v)) continue;
        if (compare(r.tag, current) <= 0) continue;
        if (!best || compare(r.tag, best->tag) > 0) best = &r;
    }
    if (!best) return std::nullopt;
    Offer o;
    o.release = *best;
    std::vector<int> v;
    parse_version(best->tag, v);
    for (size_t i = 0; i < v.size(); i++) o.version += (i ? "." : "") + std::to_string(v[i]);
    for (const auto& a : best->assets) {
        if (matches_platform(platform, a.name)) o.file = a;
        else if (a.name == SUMS_NAME) o.sums = a;
    }
    return o;
}

// The hash a SHA256SUMS file ("<64 hex>  <name>" lines, as sha256sum prints them) lists for `name`; "" when it does not.
inline std::string checksum_for(const std::string& sums, const std::string& name) {
    size_t pos = 0;
    while (pos <= sums.size()) {
        size_t end = sums.find('\n', pos);
        std::string line = sums.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
        pos = end == std::string::npos ? sums.size() + 1 : end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.size() < 66) continue;
        size_t i = 0;
        while (i < line.size() && std::isxdigit(static_cast<unsigned char>(line[i]))) i++;
        if (i != 64) continue;
        size_t j = i;
        while (j < line.size() && (line[j] == ' ' || line[j] == '\t')) j++;
        if (j == i) continue;
        if (j < line.size() && line[j] == '*') j++;  // binary mode marker
        if (line.substr(j) != name) continue;
        std::string h = line.substr(0, 64);
        for (auto& c : h) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return h;
    }
    return "";
}

// SHA-256 over data that arrives in pieces (a download is too big to hold twice).
class Sha256 {
public:
    Sha256() { reset(); }
    void reset() {
        static const uint32_t init[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
        std::memcpy(h_, init, sizeof h_);
        len_ = 0;
        fill_ = 0;
    }
    void add(const char* data, size_t n) {
        len_ += n;
        while (n) {
            size_t take = std::min(n, sizeof buf_ - fill_);
            std::memcpy(buf_ + fill_, data, take);
            fill_ += take;
            data += take;
            n -= take;
            if (fill_ == 64) {
                block(buf_);
                fill_ = 0;
            }
        }
    }
    std::string hex() {
        uint64_t bits = len_ * 8;
        unsigned char pad[72] = {0x80};
        size_t padlen = (fill_ < 56) ? 56 - fill_ : 120 - fill_;
        for (int i = 0; i < 8; i++) pad[padlen + i] = static_cast<unsigned char>((bits >> (56 - 8 * i)) & 0xFF);
        add(reinterpret_cast<const char*>(pad), padlen + 8);
        char out[65];
        for (int i = 0; i < 8; i++) std::snprintf(out + 8 * i, 9, "%08x", h_[i]);
        return std::string(out, 64);
    }

private:
    static uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
    void block(const unsigned char* p) {
        static const uint32_t K[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01,
            0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
            0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147,
            0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
            0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08,
            0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
            0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
        uint32_t w[64];
        for (int i = 0; i < 16; i++)
            w[i] = (static_cast<uint32_t>(p[4 * i]) << 24) | (static_cast<uint32_t>(p[4 * i + 1]) << 16) |
                   (static_cast<uint32_t>(p[4 * i + 2]) << 8) | static_cast<uint32_t>(p[4 * i + 3]);
        for (int i = 16; i < 64; i++) {
            uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h_[0], b = h_[1], c = h_[2], d = h_[3], e = h_[4], f = h_[5], g = h_[6], hh = h_[7];
        for (int i = 0; i < 64; i++) {
            uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            uint32_t ch = (e & f) ^ (~e & g);
            uint32_t t1 = hh + S1 + ch + K[i] + w[i];
            uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            uint32_t mj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = S0 + mj;
            hh = g;
            g = f;
            f = e;
            e = d + t1;
            d = c;
            c = b;
            b = a;
            a = t1 + t2;
        }
        h_[0] += a;
        h_[1] += b;
        h_[2] += c;
        h_[3] += d;
        h_[4] += e;
        h_[5] += f;
        h_[6] += g;
        h_[7] += hh;
    }
    uint32_t h_[8];
    uint64_t len_ = 0;
    unsigned char buf_[64];
    size_t fill_ = 0;
};

// The SHA-256 of a file as hex; "" when it cannot be read.
inline std::string file_sha256(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return "";
    Sha256 h;
    std::vector<char> buf(1 << 16);
    while (f) {
        f.read(buf.data(), static_cast<std::streamsize>(buf.size()));
        if (f.gcount() > 0) h.add(buf.data(), static_cast<size_t>(f.gcount()));
    }
    return h.hex();
}

// True when the file at `path` is what the SHA256SUMS text lists for `name`. A name the list lacks never matches.
inline bool file_matches(const std::string& path, const std::string& sums, const std::string& name) {
    std::string want = checksum_for(sums, name);
    if (want.empty()) return false;
    return file_sha256(path) == want;
}

}  // namespace arm::update
