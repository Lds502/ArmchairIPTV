// XMLTV for the guide (dopeiptv providers/epg.py: parse_xmltv, parse_xmltv_time, normalize_name, gunzip_gently, the compact
// schedules). The reader streams over the guide's bytes (a 280 MB guide is read in place, never copied into a tree) and keeps
// only what the guide needs.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <zlib.h>
#include "catalog.h"
#include "catalog_logic.h"
#include "gz.h"
#include "xml.h"

namespace arm::epg {

struct GuideError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// ---- gzip, every member of the stream (Python's gunzip_gently); throws GuideError("zlib.error") on damaged or cut-short data
// ----
inline std::string gunzip_all(const std::string& data, size_t max = gz::MAX_UNPACKED) {
    std::string out;
    size_t pos = 0;
    while (pos < data.size()) {
        z_stream z{};
        if (inflateInit2(&z, 31) != Z_OK) throw GuideError("zlib.error");
        z.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(data.data() + pos));
        z.avail_in = static_cast<uInt>(std::min<size_t>(data.size() - pos, 0x7fffffffu));
        std::vector<char> buf(1 << 18);
        int rc;
        do {
            z.next_out = reinterpret_cast<Bytef*>(buf.data());
            z.avail_out = static_cast<uInt>(buf.size());
            rc = inflate(&z, Z_NO_FLUSH);
            if (rc != Z_OK && rc != Z_STREAM_END) {
                inflateEnd(&z);
                throw GuideError("zlib.error");
            }
            if (out.size() + buf.size() - z.avail_out > max) {
                inflateEnd(&z);
                throw GuideError("the guide is too large");
            }
            out.append(buf.data(), buf.size() - z.avail_out);
            if (rc == Z_OK && z.avail_in == 0 && z.avail_out != 0) {
                inflateEnd(&z);
                throw GuideError("zlib.error");
            }
        } while (rc != Z_STREAM_END);
        pos = data.size() - z.avail_in;
        inflateEnd(&z);
        if (pos >= data.size() || data.compare(pos, 2, "\x1f\x8b", 2) != 0) break;  // padding after the last member
    }
    return out;
}
inline std::string gzip_bytes(const std::string& data, int level = 5) {
    z_stream z{};
    deflateInit2(&z, level, Z_DEFLATED, 31, 8, Z_DEFAULT_STRATEGY);
    z.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(data.data()));
    z.avail_in = static_cast<uInt>(data.size());
    std::string out;
    std::vector<char> buf(1 << 18);
    int rc;
    do {
        z.next_out = reinterpret_cast<Bytef*>(buf.data());
        z.avail_out = static_cast<uInt>(buf.size());
        rc = deflate(&z, Z_FINISH);
        out.append(buf.data(), buf.size() - z.avail_out);
    } while (rc != Z_STREAM_END);
    deflateEnd(&z);
    return out;
}

// "SE: SVT 1 HD" -> "svt1hd"
inline std::string normalize_name(const std::string& s) {
    std::vector<char32_t> keep;
    for (char32_t c : to_cps(py_lower(s)))
        if (py_isalnum_cp(c)) keep.push_back(c);
    return from_cps(keep);
}

// ---- timestamps
// ------------------------------------------------------------------------------------------------------------------
inline long long days_from_civil(long long y, unsigned m, unsigned d) {
    y -= m <= 2;
    long long era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = static_cast<unsigned>(y - era * 400), doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1,
             doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<long long>(doe) - 719468;
}
inline long long utc_seconds(long long Y, int M, int D, int h, int m, int s) {
    return days_from_civil(Y, static_cast<unsigned>(M), static_cast<unsigned>(D)) * 86400 + h * 3600 + m * 60 + s;
}
inline bool is_leap(long long y) {
    return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
}
inline int month_days(long long y, int m) {
    static const int d[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return m == 2 && is_leap(y) ? 29 : d[m - 1];
}
// the seconds the local clock shows at the instant *u* (as seconds from 1970 on a clock without zones)
inline long long local_clock(long long u) {
    std::time_t t = static_cast<std::time_t>(u);
    std::tm tm{};
    if (!localtime_r(&t, &tm)) throw GuideError("OSError");
    long long r = utc_seconds(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
    if (r < -62135596800LL || r > 253402300799LL) throw GuideError("year out of range");  // datetime has years 1 to 9999 only
    return r;
}
// datetime's way to find the instant a local wall-clock reading (fold 0) stands for
inline long long local_to_instant(long long t) {
    const long long fold = 24 * 3600;
    local_clock(t - fold);
    local_clock(t + fold);  // datetime looks a day either side first; at the ends of its range that fails
    long long lt = local_clock(t), a = lt - t, u1 = t - a, t1 = local_clock(u1), b, u2, t2;
    if (t1 == t) {
        u2 = u1 - fold;
        lt = local_clock(u2);
        b = lt - u2;
        if (a == b) return u1;
    } else
        b = t1 - u1;
    u2 = t - b;
    t2 = local_clock(u2);
    if (t2 == t) return u2;
    if (t1 == t) return u1;
    return std::max(u1, u2);
}

namespace detail {
struct Cls {
    char32_t lo, hi;
};
using Alt = std::vector<Cls>;
inline bool match_fields(const std::vector<std::vector<Alt>>& pat, const std::u32string& s, size_t idx, size_t pos,
                         std::vector<std::pair<size_t, size_t>>& got, size_t& end) {
    if (idx == pat.size()) {
        end = pos;
        return true;
    }
    for (const auto& alt : pat[idx]) {
        if (pos + alt.size() > s.size()) continue;
        bool ok = true;
        for (size_t k = 0; k < alt.size(); k++)
            if (s[pos + k] < alt[k].lo || s[pos + k] > alt[k].hi) {
                ok = false;
                break;
            }
        if (!ok) continue;
        got[idx] = {pos, alt.size()};
        if (match_fields(pat, s, idx + 1, pos + alt.size(), got, end)) return true;
    }
    return false;
}
}  // namespace detail

// parse_xmltv_time: the instant (whole seconds) of YYYYMMDDHHMMSS [+-ZZZZ], or none. Digits are ASCII only here.
inline std::optional<long long> xmltv_time(const std::string& in) {
    std::u32string s;
    for (char32_t c : to_cps(py_strip(in))) s += c;
    std::u32string head = s.substr(0, 14);
    std::string rest_utf8 = s.size() > 14 ? from_cps(std::vector<char32_t>(s.begin() + 14, s.end())) : "";
    std::u32string rest;
    for (char32_t c : to_cps(py_strip(rest_utf8))) rest += c;
    using namespace detail;
    auto D = Cls{'0', '9'};
    static const std::vector<std::vector<Alt>> pat = {
        {Alt{{'0', '9'}, {'0', '9'}, {'0', '9'}, {'0', '9'}}},
        {Alt{{'1', '1'}, {'0', '2'}}, Alt{{'0', '0'}, {'1', '9'}}, Alt{{'1', '9'}}},
        {Alt{{'3', '3'}, {'0', '1'}}, Alt{{'1', '2'}, {'0', '9'}}, Alt{{'0', '0'}, {'1', '9'}}, Alt{{'1', '9'}},
         Alt{{' ', ' '}, {'1', '9'}}},
        {Alt{{'2', '2'}, {'0', '3'}}, Alt{{'0', '1'}, {'0', '9'}}, Alt{{'0', '9'}}, Alt{{' ', ' '}, {'0', '9'}}},
        {Alt{{'0', '5'}, {'0', '9'}}, Alt{{'0', '9'}}},
        {Alt{{'6', '6'}, {'0', '1'}}, Alt{{'0', '5'}, {'0', '9'}}, Alt{{'0', '9'}}}};
    (void)D;
    std::vector<std::pair<size_t, size_t>> got(pat.size());
    size_t end = 0;
    if (!match_fields(pat, head, 0, 0, got, end) || end != head.size()) return std::nullopt;
    auto num = [&](size_t i) {
        int v = 0;
        for (size_t k = 0; k < got[i].second; k++)
            v = v * 10 + (head[got[i].first + k] == U' ' ? 0 : static_cast<int>(head[got[i].first + k] - '0'));
        return v;
    };
    long long Y = num(0);
    int M = num(1), Dd = num(2), h = num(3), mi = num(4), sec = num(5);
    if (Y < 1 || Dd > month_days(Y, M) || sec > 59) return std::nullopt;
    std::string up = from_cps(std::vector<char32_t>(rest.begin(), rest.end()));
    for (auto& c : up) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    std::u32string z = rest;
    if (up == "Z" || up == "GMT" || up == "UTC") z = U"+0000";
    long long t = utc_seconds(Y, M, Dd, h, mi, sec), result;
    if (!z.empty()) {
        // %z: [+-]HH[:]MM[[:]SS[.ffffff]] (or a capital Z)
        size_t i = 0;
        {
            auto dig = [&](size_t k) { return k < z.size() && z[k] >= '0' && z[k] <= '9'; };
            if (z.empty() || (z[0] != '+' && z[0] != '-') || !dig(1) || !dig(2)) return std::nullopt;
            int hh = (z[1] - '0') * 10 + (z[2] - '0');
            i = 3;
            if (i < z.size() && z[i] == ':') i++;
            if (!(dig(i) && z[i] >= '0' && z[i] <= '5' && dig(i + 1))) return std::nullopt;
            int mm = (z[i] - '0') * 10 + (z[i + 1] - '0');
            i += 2;
            int ss = 0;
            long long us = 0;
            size_t j = i;
            if (j < z.size() && z[j] == ':') j++;
            if (dig(j) && z[j] >= '0' && z[j] <= '5' && dig(j + 1)) {
                ss = (z[j] - '0') * 10 + (z[j + 1] - '0');
                i = j + 2;
                if (i < z.size() && z[i] == '.' && dig(i + 1)) {
                    size_t k = i + 1;
                    long long f = 0;
                    int n = 0;
                    while (k < z.size() && dig(k) && n < 6) {
                        f = f * 10 + (z[k] - '0');
                        k++;
                        n++;
                    }
                    while (n < 6) {
                        f *= 10;
                        n++;
                    }
                    us = f;
                    i = k;
                }
            }
            if (i != z.size()) return std::nullopt;
            long long off_us = ((static_cast<long long>(hh) * 3600 + mm * 60 + ss) * 1000000LL + us) * (z[0] == '-' ? -1 : 1);
            if (std::llabs(off_us) >= 86400LL * 1000000LL) return std::nullopt;
            double ts = static_cast<double>(t) - static_cast<double>(off_us) / 1e6;
            result = static_cast<long long>(ts);  // int(): toward zero
            t = static_cast<long long>(std::floor(ts));
        }
    } else {
        try {
            result = local_to_instant(t);
        } catch (const GuideError&) {
            return std::nullopt;
        }
        t = result;
    }
    if (t < -62135596800LL || t > 253402300799LL) return std::nullopt;  // years 1 to 9999
    try {
        local_clock(result);
    } catch (const GuideError&) {
        return std::nullopt;
    }  // and so must the local reading be
    return result;
}

// ---- compact schedules
// -------------------------------------------------------------------------------------------------------------- Every distinct
// text once; id 0 is "".
class TextPool {
public:
    TextPool() {
        off_.push_back(0);
        off_.push_back(0);
    }  // id 0 = ""
    uint32_t intern(std::string_view s) {
        if (s.empty()) return 0;
        if ((count_ + 1) * 2 > slots_.size()) grow();
        uint64_t h = hash(s);
        size_t mask = slots_.size() - 1, i = h & mask;
        while (slots_[i] != EMPTY) {
            uint32_t id = slots_[i];
            if (get(id) == s) return id;
            i = (i + 1) & mask;
        }
        uint32_t id = static_cast<uint32_t>(off_.size() - 1);
        arena_.append(s.data(), s.size());
        off_.push_back(static_cast<uint32_t>(arena_.size()));
        slots_[i] = id;
        count_++;
        return id;
    }
    std::string_view get(uint32_t id) const { return std::string_view(arena_).substr(off_[id], off_[id + 1] - off_[id]); }
    size_t size() const { return off_.size() - 1; }
    void finish() {
        arena_.shrink_to_fit();
        off_.shrink_to_fit();
        std::vector<uint32_t>().swap(slots_);
        count_ = 0;
    }
    // the stored form: the arena and its offsets
    const std::string& arena() const { return arena_; }
    const std::vector<uint32_t>& offsets() const { return off_; }
    static std::shared_ptr<TextPool> from_parts(std::string arena, std::vector<uint32_t> off) {
        auto p = std::make_shared<TextPool>();
        p->arena_ = std::move(arena);
        p->off_ = std::move(off);
        return p;
    }

private:
    static constexpr uint32_t EMPTY = 0xffffffffu;
    std::string arena_;
    std::vector<uint32_t> off_, slots_;
    size_t count_ = 0;
    static uint64_t hash(std::string_view s) {
        uint64_t h = 1469598103934665603ULL;
        for (unsigned char c : s) {
            h ^= c;
            h *= 1099511628211ULL;
        }
        return h ^ (h >> 29);
    }
    void grow() {
        size_t n = slots_.empty() ? 1024 : slots_.size() * 2;
        std::vector<uint32_t> fresh(n, EMPTY);
        for (uint32_t id = 1; id + 1 < off_.size(); id++) {
            size_t i = hash(get(id)) & (n - 1);
            while (fresh[i] != EMPTY) i = (i + 1) & (n - 1);
            fresh[i] = id;
        }
        slots_.swap(fresh);
    }
};

// One channel's programmes in start order: the times as numbers, the texts as ids into a pool shared by every channel.
struct CompactSchedule : Schedule {
    std::vector<int64_t> starts, stops;
    std::vector<uint32_t> titles, descs;
    std::shared_ptr<const TextPool> pool;
    size_t size() const override { return starts.size(); }
    double start(size_t i) const override { return static_cast<double>(starts[i]); }
    double stop(size_t i) const override { return static_cast<double>(stops[i]); }
    std::string_view title(size_t i) const override { return pool->get(titles[i]); }
    std::string_view desc(size_t i) const override { return pool->get(descs[i]); }
};

// what parse_xmltv returns: the schedules by channel id (in the order the channels first had a programme), the channel id by
// normalised name
struct GuideData {
    std::vector<std::pair<std::string, std::shared_ptr<CompactSchedule>>> by_id;
    std::unordered_map<std::string, size_t> index;  // id -> position in by_id
    std::map<std::string, std::string> by_name;
    std::shared_ptr<const TextPool> pool;
    const CompactSchedule* find(const std::string& id) const {
        auto it = index.find(id);
        return it == index.end() ? nullptr : by_id[it->second].second.get();
    }
    void add(std::string id, std::shared_ptr<CompactSchedule> s) {
        index[id] = by_id.size();
        by_id.push_back({std::move(id), std::move(s)});
    }
};

// ---- the reader
// ---------------------------------------------------------------------------------------------------------------------
namespace detail {

inline bool valid_utf8_xml(std::string_view s) {  // UTF-8 well formed, and only characters XML allows
    size_t i = 0, n = s.size();
    while (i < n) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) {
            if (c < 0x20 && c != '\t' && c != '\n' && c != '\r') return false;
            i++;
            continue;
        }
        size_t len;
        uint32_t cp;
        if (c >= 0xC2 && c <= 0xDF) {
            len = 2;
            cp = c & 0x1F;
        } else if (c >= 0xE0 && c <= 0xEF) {
            len = 3;
            cp = c & 0x0F;
        } else if (c >= 0xF0 && c <= 0xF4) {
            len = 4;
            cp = c & 0x07;
        } else
            return false;
        if (i + len > n) return false;
        for (size_t k = 1; k < len; k++) {
            unsigned char d = static_cast<unsigned char>(s[i + k]);
            if ((d & 0xC0) != 0x80) return false;
            cp = (cp << 6) | (d & 0x3F);
        }
        if ((len == 3 && cp < 0x800) || (len == 4 && (cp < 0x10000 || cp > 0x10FFFF)) || (cp >= 0xD800 && cp <= 0xDFFF) ||
            cp == 0xFFFE || cp == 0xFFFF)
            return false;
        i += len;
    }
    return true;
}

struct Attr {
    std::string name, value;
};

struct Frame {
    std::string qname;
    int kind = 0;   // 1 programme, 2 channel (a plain tag)
    int slot = -1;  // what its leading text is kept for: 0 title, 1 desc, 2 display-name
    size_t ns_mark = 0;
    bool text_open = true, plain = false;
    std::string text;
    // a programme
    std::string channel, start, stop, title, desc;
    bool has_title = false, has_desc = false;
    // a channel
    std::string id;
    std::vector<std::string> names;
};

struct Scanner {
    std::string_view s;
    size_t i = 0;
    std::vector<Frame> stack;
    std::vector<std::pair<std::string, std::string>> ns;  // prefix ("" for the default) -> uri, innermost last
    bool root_done = false, root_seen = false;
    std::function<void(const std::string& id, const std::vector<std::string>& names)> on_channel;
    std::function<void(const std::string& channel, const std::string& start, const std::string& stop, const std::string& title,
                       const std::string& desc)>
        on_programme;

    [[noreturn]] void fail() { throw GuideError("ParseError"); }
    bool more() const { return i < s.size(); }
    static bool ws(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
    void skip_ws() {
        while (more() && ws(s[i])) i++;
    }
    bool at(const char* lit) const {
        size_t n = std::char_traits<char>::length(lit);
        return s.compare(i, n, lit) == 0 && i + n <= s.size();
    }
    static bool name_start(unsigned char c) { return std::isalpha(c) || c == '_' || c == ':' || c >= 0x80; }
    static bool name_char(unsigned char c) { return name_start(c) || std::isdigit(c) || c == '-' || c == '.'; }
    std::string read_name() {
        if (!more() || !name_start(static_cast<unsigned char>(s[i]))) fail();
        size_t b = i++;
        while (more() && name_char(static_cast<unsigned char>(s[i]))) i++;
        return std::string(s.substr(b, i - b));
    }
    // character data up to *stop*, entities decoded, line ends normalised; appended to out when out is given
    bool lenient =
        false;  // a DOCTYPE with an external subset or a %reference: expat lets an undefined entity in an attribute value go
    void entity(std::string& out, bool in_attr = false) {  // at '&'
        size_t semi = s.find(';', i);
        if (semi == std::string_view::npos) fail();
        if (semi - i > 12) {
            if (!(lenient && in_attr)) fail();
            size_t k = i + 1;
            if (k >= semi || !name_start(static_cast<unsigned char>(s[k]))) fail();
            for (k++; k < semi; k++)
                if (!name_char(static_cast<unsigned char>(s[k]))) fail();
            i = semi + 1;
            return;
        }
        std::string_view e = s.substr(i + 1, semi - i - 1);
        if (e == "lt")
            out += '<';
        else if (e == "gt")
            out += '>';
        else if (e == "amp")
            out += '&';
        else if (e == "quot")
            out += '"';
        else if (e == "apos")
            out += '\'';
        else if (!e.empty() && e[0] == '#') {
            uint32_t cp = 0;
            size_t k = 1;
            int base = 10;
            if (k < e.size() && e[k] == 'x') {
                base = 16;
                k++;
            }
            if (k >= e.size()) fail();
            for (; k < e.size(); k++) {
                char c = e[k];
                int d;
                if (c >= '0' && c <= '9')
                    d = c - '0';
                else if (base == 16 && c >= 'a' && c <= 'f')
                    d = c - 'a' + 10;
                else if (base == 16 && c >= 'A' && c <= 'F')
                    d = c - 'A' + 10;
                else
                    fail();
                cp = cp * static_cast<uint32_t>(base) + static_cast<uint32_t>(d);
                if (cp > 0x10FFFF) fail();
            }
            if (!(cp == 9 || cp == 10 || cp == 13 || (cp >= 0x20 && cp <= 0xD7FF) || (cp >= 0xE000 && cp <= 0xFFFD) ||
                  (cp >= 0x10000 && cp <= 0x10FFFF)))
                fail();
            out += from_cps({static_cast<char32_t>(cp)});
        } else {
            if (!(lenient && in_attr) || e.empty() || !name_start(static_cast<unsigned char>(e[0]))) fail();
            for (size_t k = 1; k < e.size(); k++)
                if (!name_char(static_cast<unsigned char>(e[k]))) fail();
        }
        i = semi + 1;
    }
    void text_run(std::string* out) {  // until the next '<'
        while (more() && s[i] != '<') {
            char c = s[i];
            if (c == '&') {
                std::string tmp;
                entity(out ? *out : tmp);
                continue;
            }
            if (c == ']' && at("]]>")) fail();
            if (c == '\r') {
                if (out) *out += '\n';
                i++;
                if (more() && s[i] == '\n') i++;
                continue;
            }
            if (out) *out += c;
            i++;
        }
    }
    void skip_to(const char* end_lit) {
        size_t p = s.find(end_lit, i);
        if (p == std::string_view::npos) fail();
        i = p + std::char_traits<char>::length(end_lit);
    }
    void comment() {  // at "<!--"
        i += 4;
        size_t p = s.find("--", i);
        if (p == std::string_view::npos || p + 2 >= s.size() || s[p + 2] != '>') fail();
        i = p + 3;
    }
    void pi() {  // at "<?"
        i += 2;
        std::string target = read_name();
        std::string low;
        for (char c : target) low += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (low == "xml") fail();
        if (!at("?>") && !(more() && ws(s[i]))) fail();
        skip_to("?>");
    }
    void doctype() {  // at "<!DOCTYPE"
        i += 9;
        if (!more() || !ws(s[i])) fail();
        skip_ws();
        read_name();
        {  // SYSTEM|PUBLIC ...: an external subset
            size_t k = i;
            while (k < s.size() && ws(s[k])) k++;
            if (s.substr(k, 6) == "SYSTEM" || s.substr(k, 6) == "PUBLIC") lenient = true;
        }
        char q = 0;
        while (more()) {  // up to the internal subset or the end
            char c = s[i];
            if (q) {
                if (c == q) q = 0;
                i++;
                continue;
            }
            if (c == '"' || c == '\'') {
                q = c;
                i++;
                continue;
            }
            if (c == '[' || c == '>') break;
            if (c == '<') fail();
            i++;
        }
        if (!more() || q) fail();
        if (s[i] == '[') {
            i++;
            bool in_decl = false;
            for (;;) {
                if (!more()) fail();
                char c = s[i];
                if (q) {
                    if (c == q) q = 0;
                    i++;
                    continue;
                }
                if (in_decl) {
                    if (c == '"' || c == '\'')
                        q = c;
                    else if (c == '<')
                        fail();
                    else if (c == '>')
                        in_decl = false;
                    i++;
                    continue;
                }
                if (ws(c)) {
                    i++;
                    continue;
                }
                if (c == ']') {
                    i++;
                    break;
                }
                if (c == '%') {
                    i++;
                    if (!more() || !name_start(static_cast<unsigned char>(s[i]))) fail();
                    while (more() && name_char(static_cast<unsigned char>(s[i]))) i++;
                    if (!more() || s[i] != ';') fail();
                    i++;
                    lenient = true;
                    continue;
                }
                if (c != '<') fail();
                if (at("<!--")) {
                    comment();
                    continue;
                }
                if (at("<?")) {
                    pi();
                    continue;
                }
                if (at("<!ELEMENT") || at("<!ATTLIST") || at("<!ENTITY") || at("<!NOTATION")) {
                    in_decl = true;
                    i += 2;
                    continue;
                }
                fail();
            }
            skip_ws();
        }
        if (!more() || s[i] != '>') fail();
        i++;
    }
    std::string lookup(const std::string& prefix, bool* found) {
        for (size_t k = ns.size(); k-- > 0;)
            if (ns[k].first == prefix) {
                *found = true;
                return ns[k].second;
            }
        *found = false;
        return "";
    }
    void start_tag() {  // at '<' of an element
        i++;
        std::string qname = read_name();
        std::vector<Attr> attrs;
        for (;;) {
            bool had_ws = more() && ws(s[i]);
            skip_ws();
            if (!more()) fail();
            if (s[i] == '>' || s[i] == '/') break;
            if (!had_ws) fail();
            Attr a;
            a.name = read_name();
            skip_ws();
            if (!more() || s[i] != '=') fail();
            i++;
            skip_ws();
            if (!more() || (s[i] != '"' && s[i] != '\'')) fail();
            char q = s[i++];
            for (;;) {
                if (!more()) fail();
                char c = s[i];
                if (c == q) {
                    i++;
                    break;
                }
                if (c == '<') fail();
                if (c == '&') {
                    entity(a.value, true);
                    continue;
                }
                if (c == '\r') {
                    a.value += ' ';
                    i++;
                    if (more() && s[i] == '\n') i++;
                    continue;
                }
                a.value += (c == '\t' || c == '\n') ? ' ' : c;
                i++;
            }
            for (const auto& o : attrs)
                if (o.name == a.name) fail();
            attrs.push_back(std::move(a));
        }
        bool selfclosed = false;
        if (s[i] == '/') {
            i++;
            if (!more() || s[i] != '>') fail();
            selfclosed = true;
        }
        i++;
        if (root_done) fail();
        root_seen = true;
        size_t mark = ns.size();
        for (const auto& a : attrs) {
            if (a.name == "xmlns")
                ns.push_back({"", a.value});
            else if (a.name.compare(0, 6, "xmlns:") == 0) {
                if (a.name.size() == 6 || a.value.empty()) fail();
                ns.push_back({a.name.substr(6), a.value});
            }
        }
        auto colon = qname.find(':');
        bool plain = true;
        if (colon != std::string::npos) {
            if (colon == 0 || colon + 1 == qname.size()) fail();
            bool f;
            lookup(qname.substr(0, colon), &f);
            if (!f && qname.compare(0, 4, "xml:") != 0) fail();
            plain = false;
        } else {
            bool f;
            lookup("", &f);
            std::string uri = f ? lookup("", &f) : "";
            if (f && !uri.empty()) plain = false;
        }
        for (const auto& a : attrs) {  // a prefix on an attribute must be bound too
            auto c = a.name.find(':');
            if (c != std::string::npos && a.name.compare(0, 6, "xmlns:") != 0 && a.name.compare(0, 4, "xml:") != 0) {
                bool f;
                lookup(a.name.substr(0, c), &f);
                if (!f) fail();
            }
        }
        if (!stack.empty()) stack.back().text_open = false;
        Frame f;
        f.qname = qname;
        f.plain = plain;
        f.ns_mark = mark;
        auto attr = [&](const char* n) -> std::string {
            for (const auto& a : attrs)
                if (a.name == n) return a.value;
            return std::string();
        };
        if (plain && qname == "programme") {
            f.kind = 1;
            f.channel = attr("channel");
            f.start = attr("start");
            f.stop = attr("stop");
        } else if (plain && qname == "channel") {
            f.kind = 2;
            f.id = attr("id");
        } else if (plain && !stack.empty()) {
            Frame& p = stack.back();
            if (p.kind == 1 && p.plain && qname == "title" && !p.has_title) {
                f.slot = 0;
                p.has_title = true;
            } else if (p.kind == 1 && p.plain && qname == "desc" && !p.has_desc) {
                f.slot = 1;
                p.has_desc = true;
            } else if (p.kind == 2 && qname == "display-name")
                f.slot = 2;
        }
        stack.push_back(std::move(f));
        if (selfclosed) end_element(qname);
    }
    void end_element(const std::string& qname) {
        if (stack.empty() || stack.back().qname != qname) fail();
        Frame f = std::move(stack.back());
        stack.pop_back();
        ns.resize(f.ns_mark);
        if (stack.empty()) root_done = true;
        if (f.slot >= 0 && !stack.empty()) {
            Frame& p = stack.back();
            if (f.slot == 0)
                p.title = f.text;
            else if (f.slot == 1)
                p.desc = f.text;
            else
                p.names.push_back(f.text);
        }
        if (f.kind == 1 && on_programme)
            on_programme(f.channel, f.start, f.stop, f.title, f.desc);
        else if (f.kind == 2 && on_channel)
            on_channel(f.id, f.names);
    }
    // <?xml version="1.0" [encoding="x"] [standalone="yes|no"] ?> as the first thing of the text
    void xml_decl() {
        if (!(at("<?xml") && i + 5 < s.size() && ws(s[i + 5]))) return;
        i += 5;
        auto word = [&](const char* w) {
            size_t n = std::char_traits<char>::length(w);
            if (s.substr(i, n) != w) return false;
            i += n;
            return true;
        };
        auto eq_quoted = [&](auto valid) {
            skip_ws();
            if (!more() || s[i] != '=') fail();
            i++;
            skip_ws();
            if (!more() || (s[i] != '"' && s[i] != '\'')) fail();
            char q = s[i++];
            std::string v;
            while (more() && s[i] != q) {
                if (static_cast<unsigned char>(s[i]) >= 128) fail();
                v += s[i++];
            }
            if (!more()) fail();
            i++;
            if (!valid(v)) fail();
        };
        skip_ws();
        if (!word("version")) fail();
        eq_quoted([](const std::string& v) {
            if (v.size() < 3 || v[0] != '1' || v[1] != '.') return false;
            for (size_t k = 2; k < v.size(); k++)
                if (!std::isdigit(static_cast<unsigned char>(v[k]))) return false;
            return true;
        });
        bool sp = more() && ws(s[i]);
        skip_ws();
        if (sp && s.substr(i, 8) == "encoding") {
            word("encoding");
            eq_quoted([](const std::string& v) {
                if (v.empty() || !std::isalpha(static_cast<unsigned char>(v[0]))) return false;
                for (char c : v)
                    if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '_' || c == '-')) return false;
                return true;
            });
            sp = more() && ws(s[i]);
            skip_ws();
        }
        if (sp && s.substr(i, 10) == "standalone") {
            word("standalone");
            eq_quoted([](const std::string& v) { return v == "yes" || v == "no"; });
            skip_ws();
        }
        if (!at("?>")) fail();
        i += 2;
    }
    void run() {
        if (s.substr(0, 3) == "\xEF\xBB\xBF") i = 3;
        xml_decl();
        for (;;) {  // the whole document
            if (stack.empty()) {
                skip_ws();
                if (!more()) break;
                if (s[i] != '<') fail();
            } else if (more() && s[i] != '<') {
                Frame& f = stack.back();
                text_run(f.slot >= 0 && f.text_open ? &f.text : nullptr);
                continue;
            }
            if (!more()) fail();  // an element left open
            if (at("<!--")) {
                comment();
                continue;
            }
            if (at("<?")) {
                pi();
                continue;
            }
            if (at("<![CDATA[")) {
                if (stack.empty()) fail();
                i += 9;
                size_t p = s.find("]]>", i);
                if (p == std::string_view::npos) fail();
                Frame& f = stack.back();
                if (f.slot >= 0 && f.text_open) f.text.append(s.substr(i, p - i));
                i = p + 3;
                continue;
            }
            if (at("<!DOCTYPE")) {
                if (!stack.empty() || root_seen) fail();
                doctype();
                continue;
            }
            if (at("</")) {
                i += 2;
                std::string qn = read_name();
                skip_ws();
                if (!more() || s[i] != '>') fail();
                i++;
                end_element(qn);
                continue;
            }
            if (s.size() > i + 1 && (s[i + 1] == '!')) fail();
            start_tag();
        }
        if (!root_seen || !stack.empty()) fail();
    }
};

}  // namespace detail

// the encoding an XML declaration names, lower-cased ("" when none)
inline std::string declared_encoding(std::string_view head) {
    if (head.substr(0, 3) == "\xEF\xBB\xBF") head.remove_prefix(3);
    if (head.substr(0, 5) != "<?xml" || head.size() < 6 || !detail::Scanner::ws(head[5])) return "";
    size_t end = head.find("?>");
    std::string_view d = head.substr(0, end == std::string_view::npos ? head.size() : end);
    size_t e = d.find("encoding");
    if (e == std::string_view::npos) return "";
    size_t q = d.find_first_of("\"'", e);
    if (q == std::string_view::npos) return "";
    size_t q2 = d.find(d[q], q + 1);
    if (q2 == std::string_view::npos) return "";
    std::string name(d.substr(q + 1, q2 - q - 1));
    for (auto& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return name;
}

// parse_xmltv: the XMLTV in *data* (plain or gzipped) as schedules and names. *now* is the wall clock in seconds.
inline GuideData parse_xmltv(std::string data, int keep_past_days, double now) {
    if (data.size() >= 2 && data[0] == '\x1f' && data[1] == '\x8b') {
        try {
            data = gunzip_all(data);
        } catch (const GuideError&) {
        }
    }
    if (data.substr(0, 65536).find("<!ENTITY") != std::string::npos)
        throw GuideError("XMLTV declares internal entities; refusing to parse");
    std::string enc = declared_encoding(data.substr(0, 512));
    if (!enc.empty() && enc != "utf-8" && enc != "utf8" && enc != "us-ascii" && enc != "ascii") {
        auto text = xmlp::decode_strict(data, enc);
        if (!text) throw GuideError("unknown encoding");
        data = std::move(*text);
    }
    if (!detail::valid_utf8_xml(data)) throw GuideError("not well-formed");
    double cutoff = now - keep_past_days * 86400.0;
    struct Row {
        int64_t start, stop;
        uint32_t title, desc;
    };
    struct Key {
        int64_t start;
        uint32_t low;
        bool operator==(const Key& o) const { return start == o.start && low == o.low; }
    };
    struct KeyHash {
        size_t operator()(const Key& k) const { return std::hash<int64_t>()(k.start) * 1000003u ^ std::hash<uint32_t>()(k.low); }
    };
    struct Chan {
        std::string id;
        std::vector<Row> rows;
        std::unordered_set<Key, KeyHash> seen;
    };
    std::vector<Chan> chans;
    std::unordered_map<std::string, size_t> where;
    auto pool = std::make_shared<TextPool>();
    TextPool lows;  // the lower-cased titles, for telling reruns of one airing apart
    GuideData out;
    detail::Scanner sc;
    sc.s = data;
    sc.on_channel = [&](const std::string& id_raw, const std::vector<std::string>& names) {
        std::string cid = py_lower(py_strip(id_raw));
        if (cid.empty()) return;
        for (const auto& n : names) {
            std::string name = normalize_name(n);
            if (!name.empty()) out.by_name.emplace(name, cid);
        }
    };
    sc.on_programme = [&](const std::string& ch, const std::string& st, const std::string& sp, const std::string& title_raw,
                          const std::string& desc_raw) {
        std::string cid = py_lower(py_strip(ch));
        auto start = xmltv_time(st), stop = xmltv_time(sp);
        std::string title = py_strip(title_raw);
        if (cid.empty() || !start || !stop || !(static_cast<double>(*stop) > cutoff)) return;
        size_t idx;
        auto it = where.find(cid);
        if (it == where.end()) {
            idx = chans.size();
            where[cid] = idx;
            chans.push_back(Chan{cid, {}, {}});
        } else
            idx = it->second;
        Chan& c = chans[idx];
        if (!c.seen.insert(Key{*start, lows.intern(py_lower(title))}).second) return;
        c.rows.push_back(Row{*start, *stop, pool->intern(title), pool->intern(py_strip(desc_raw))});
    };
    sc.run();
    for (auto& c : chans) {
        std::stable_sort(c.rows.begin(), c.rows.end(), [](const Row& a, const Row& b) { return a.start < b.start; });
        auto s = std::make_shared<CompactSchedule>();
        s->pool = pool;
        s->starts.reserve(c.rows.size());
        s->stops.reserve(c.rows.size());
        s->titles.reserve(c.rows.size());
        s->descs.reserve(c.rows.size());
        for (const auto& r : c.rows) {
            s->starts.push_back(r.start);
            s->stops.push_back(r.stop);
            s->titles.push_back(r.title);
            s->descs.push_back(r.desc);
        }
        out.add(c.id, std::move(s));
        std::vector<Row>().swap(c.rows);
        std::unordered_set<Key, KeyHash>().swap(c.seen);
    }
    pool->finish();
    out.pool = pool;
    return out;
}

}  // namespace arm::epg
