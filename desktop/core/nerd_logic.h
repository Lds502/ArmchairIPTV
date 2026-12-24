// Nerd, the settings for people who want to set things: the HLS quality cap (core/hls_cap.py), the user's own channel numbers
// (core/channel_numbers.py), what the options ask of the player and the network (core/nerd.py), and the touches on a channel
// list (core/nerd_lists.py). Reading mpv's own state, the files on disk and the system's interfaces go through small functions
// here the Qt layer can replace.
#pragma once
#include "platform.h"
#include <dirent.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <winsock2.h>
#include <iphlpapi.h>
#include "win_undef.h"
#else
#include <net/if.h>
#endif
#include <algorithm>
#include <cmath>
#include <fstream>
#include <set>
#include <sstream>
#include <cstring>
#include "nfkd_table.h"
#include "settings.h"
#include "stalker_logic.h"

namespace arm {

inline long long int_or_throw(const Json& v) {
    auto n = py_int(v);
    if (!n) throw std::runtime_error("ValueError");
    return *n;
}

// ---- hls_cap.py ---------------------------------------------------------------------------------------------------------------
struct Cap {
    long long height = 0, bits = 0;
    bool lowest = false;
    bool active() const { return lowest || height > 0 || bits > 0; }
    bool picks() const { return height > 0 && !lowest; }
};
inline Cap cap_of(const Json& quality, const Json& kbps) {
    std::string q = py_lower(py_strip(py_str(or_(quality, Json("")))));
    while (!q.empty() && q.back() == 'p') q.pop_back();
    long long bits = 0;
    Json k = or_(kbps, Json(0));
    if (auto f = py_float(k.is_string() ? Json(py_strip(k.str()))
                                        : k)) {  // float("nan") is a ValueError (0 bits); inf raises OverflowError
        if (std::isinf(*f)) throw std::runtime_error("OverflowError");
        if (!std::isnan(*f)) bits = std::max(0LL, static_cast<long long>(*f)) * 1000;
    } else if (!k.is_string() && !k.is_number() && !k.is_bool())
        bits = 0;
    Cap c;
    if (q == "lowest") {
        c.lowest = true;
        return c;
    }
    c.height = q == "1080" ? 1080 : q == "720" ? 720 : q == "480" ? 480 : 0;
    c.bits = bits;
    return c;
}
using OptionPairs = std::vector<std::pair<std::string, std::string>>;
inline OptionPairs hls_mpv_options(const Cap& cap, bool picker = true) {
    if (cap.lowest || (cap.picks() && picker)) return {{"hls-bitrate", "min"}};
    if (cap.bits) return {{"hls-bitrate", std::to_string(cap.bits)}};
    return {};
}
inline std::string describe(const Cap& cap) {
    if (cap.lowest) return "the lowest quality";
    std::vector<std::string> parts;
    if (cap.height) parts.push_back(std::to_string(cap.height) + "p");
    if (cap.bits) parts.push_back(std::to_string(cap.bits / 1000) + " kbit/s");
    return parts.empty() ? "the best quality" : join(parts, " and ");
}
inline long long hls_int(const Json& v) {
    if (!v.truthy()) return 0;
    auto n = py_int(v);
    return n ? *n : 0;
}
inline long long track_lines(const Json& t) {
    long long h = hls_int(t.get("demux-h")), w = hls_int(t.get("demux-w"));
    return h ? std::max(h, static_cast<long long>(std::nearbyint(static_cast<double>(w) * 9 / 16))) : 0;
}
inline std::vector<Json> hls_variants(const std::vector<Json>& tracks, const std::string& kind) {
    std::vector<Json> o;
    for (const auto& t : tracks)
        if (t.is_object() && t.get("type").is_string() && t.get("type").str() == kind && hls_int(t.get("hls-bitrate")) > 0 &&
            !t.get("id").is_null() && !t.get("albumart").truthy() && !t.get("image").truthy())
            o.push_back(t);
    return o;
}
inline std::optional<Json> same_variant_audio(const std::vector<Json>& tracks, const Json& video) {
    Json prog = video.get("program-id");
    if (prog.is_null()) return std::nullopt;
    auto audio = hls_variants(tracks, "audio");
    std::vector<Json> mine;
    for (auto& t : audio)
        if (py_eq(t.get("program-id"), prog)) mine.push_back(t);
    if (mine.empty()) return std::nullopt;
    const Json* now = nullptr;
    for (auto& t : audio)
        if (t.get("selected").truthy()) {
            now = &t;
            break;
        }
    if (!now) return std::nullopt;
    for (auto& t : mine)
        if (py_eq(t, *now)) return std::nullopt;
    for (const char* key : {"lang", "title"})
        for (auto& t : mine)
            if (now->get(key).truthy() && py_eq(t.get(key), now->get(key))) return t;
    return mine[0];
}
inline Json hls_pick(const Json& tracks_in, const Cap& cap) {
    Json out = Json::object();
    if (!cap.picks()) return out;
    std::vector<Json> tracks = tracks_in.truthy() && tracks_in.is_array() ? tracks_in.items() : std::vector<Json>{};
    auto any_video = hls_variants(tracks, "video");
    std::vector<Json> video;
    for (auto& t : any_video)
        if (track_lines(t)) video.push_back(t);
    if (video.size() < 2) {
        auto audio = hls_variants(tracks, "audio");
        if (!any_video.empty() || audio.size() < 2) return out;
        std::vector<Json> ok;
        for (auto& t : audio)
            if (!cap.bits || hls_int(t.get("hls-bitrate")) <= cap.bits) ok.push_back(t);
        const Json* best = nullptr;
        if (!ok.empty()) {
            for (auto& t : ok)
                if (!best || hls_int(t.get("hls-bitrate")) > hls_int(best->get("hls-bitrate"))) best = &t;
        } else {
            for (auto& t : audio)
                if (!best || hls_int(t.get("hls-bitrate")) < hls_int(best->get("hls-bitrate"))) best = &t;
        }
        if (!best->get("selected").truthy()) out.set("aid", static_cast<int64_t>(int_or_throw(best->get("id"))));
        return out;
    }
    std::vector<Json> fits;
    for (auto& t : video)
        if (track_lines(t) <= cap.height + 16 && (!cap.bits || hls_int(t.get("hls-bitrate")) <= cap.bits)) fits.push_back(t);
    auto key = [](const Json& t) { return std::make_pair(track_lines(t), hls_int(t.get("hls-bitrate"))); };
    const Json* best = nullptr;
    if (!fits.empty()) {
        for (auto& t : fits)
            if (!best || key(t) > key(*best)) best = &t;
    } else {
        for (auto& t : video)
            if (!best || key(t) < key(*best)) best = &t;
    }
    Json chosen = *best;
    if (!chosen.get("selected").truthy()) out.set("vid", static_cast<int64_t>(int_or_throw(chosen.get("id"))));
    auto aud = same_variant_audio(tracks, chosen);
    if (aud) out.set("aid", static_cast<int64_t>(int_or_throw(aud->get("id"))));
    return out;
}

// ---- channel_numbers.py
// --------------------------------------------------------------------------------------------------------
inline constexpr long long MAX_CHANNEL_NUMBER = 99999;
struct NumMap {  // {stream id: number}, in the order they were given
    std::vector<std::pair<std::string, long long>> v;
    const long long* find(const std::string& k) const {
        for (auto& p : v)
            if (p.first == k) return &p.second;
        return nullptr;
    }
    void put(const std::string& k, long long n) {
        for (auto& p : v)
            if (p.first == k) {
                p.second = n;
                return;
            }
        v.push_back({k, n});
    }
    void pop(const std::string& k) {
        for (auto it = v.begin(); it != v.end(); ++it)
            if (it->first == k) {
                v.erase(it);
                return;
            }
    }
    bool empty() const { return v.empty(); }
    size_t size() const { return v.size(); }
};
inline std::string chno_key(const std::string& pid) {
    return "nerd_chno_" + pid;
}
inline std::optional<long long> chno_valid(const Json& number) {
    if (number.is_bool()) return std::nullopt;
    auto n = py_int(Json(py_strip(py_str(number))));
    if (!n || *n < 1 || *n > MAX_CHANNEL_NUMBER) return std::nullopt;
    return n;
}
inline NumMap chno_parse(const std::string& raw) {
    NumMap out;
    auto data = Json::parse(raw.empty() ? "{}" : raw);
    if (!data || !data->is_object()) return out;
    for (const auto& kv : data->members()) {
        auto n = chno_valid(kv.second);
        if (n && !kv.first.empty()) out.put(kv.first, *n);
    }
    return out;
}
inline NumMap chno_stored(const Settings* s, const std::string& pid) {
    if (!s || pid.empty()) return {};
    return chno_parse(s->get(chno_key(pid), ""));
}
inline void chno_save(Settings& s, const std::string& pid, const NumMap& numbers) {
    std::string raw;
    if (!numbers.empty()) {
        auto sorted = numbers.v;
        std::stable_sort(sorted.begin(), sorted.end(), [](auto& a, auto& b) { return a.first < b.first; });
        Json o = Json::object();
        for (auto& p : sorted) o.set(p.first, static_cast<int64_t>(p.second));
        raw = o.dump();
    }
    s.set(chno_key(pid), raw);
}
inline std::optional<std::string> chno_holder(const NumMap& numbers, long long number) {
    for (auto& p : numbers.v)
        if (p.second == number) return p.first;
    return std::nullopt;
}
inline std::optional<std::string> chno_set(Settings& s, const std::string& pid, const Json& stream_id, const Json& number) {
    std::string sid = py_str(stream_id);
    NumMap numbers = chno_stored(&s, pid);
    auto n = chno_valid(number);
    std::optional<std::string> moved;
    if (!n)
        numbers.pop(sid);
    else {
        moved = chno_holder(numbers, *n);
        if (moved && *moved == sid)
            moved.reset();
        else if (moved)
            numbers.pop(*moved);
        numbers.put(sid, *n);
    }
    chno_save(s, pid, numbers);
    return moved;
}
inline long long chno_clear_all(Settings& s, const std::string& pid) {
    long long c = static_cast<long long>(chno_stored(&s, pid).size());
    chno_save(s, pid, {});
    return c;
}
inline NumMap chno_number_all(Settings& s, const std::string& pid, const std::vector<Json>& rows, bool keep = true) {
    NumMap numbers = keep ? chno_stored(&s, pid) : NumMap{};
    std::set<long long> taken;
    for (auto& p : numbers.v) taken.insert(p.second);
    long long nxt = 1;
    for (const auto& row : rows) {
        Json sid = row.get("stream_id");
        if (sid.is_null() || row.get("_header").truthy() || numbers.find(py_str(sid))) continue;
        while (taken.count(nxt)) nxt++;
        if (nxt > MAX_CHANNEL_NUMBER) break;
        numbers.put(py_str(sid), nxt);
        taken.insert(nxt);
        nxt++;
    }
    chno_save(s, pid, numbers);
    return numbers;
}
inline Json own_number(const Json& row) {
    return row.has("_num_own") ? row.get("_num_own") : row.get("num");
}
inline Json chno_shown(const Json& row, const NumMap& numbers) {
    const long long* c = numbers.empty() ? nullptr : numbers.find(py_str(row.get("stream_id")));
    return c ? Json(static_cast<int64_t>(*c)) : own_number(row);
}
inline std::optional<size_t> chno_find(const std::vector<Json>& rows, const Json& number, const NumMap& numbers) {
    auto n = chno_valid(number);
    if (!n) return std::nullopt;
    if (auto sid = chno_holder(numbers, *n)) {
        for (size_t i = 0; i < rows.size(); i++)
            if (py_str(rows[i].get("stream_id")) == *sid && !rows[i].get("_header").truthy()) return i;
        return std::nullopt;
    }
    for (size_t i = 0; i < rows.size(); i++) {
        Json rid = rows[i].get("stream_id");
        if (rid.is_null() || rows[i].get("_header").truthy() || numbers.find(py_str(rid))) continue;
        auto own = chno_valid(own_number(rows[i]));
        if (own && *own == *n) return i;
    }
    return std::nullopt;
}
// Sources whose rows were given a number this run: only those can carry one to take back.
inline std::set<std::string>& chno_applied() {
    static std::set<std::string> s;
    return s;
}
inline void chno_apply(std::vector<Json>& rows, const std::string& pid, const NumMap& numbers) {
    if (rows.empty() || (numbers.empty() && !chno_applied().count(pid))) return;
    if (!numbers.empty()) chno_applied().insert(pid);
    for (auto& row : rows) {
        Json sid = row.get("stream_id");
        const long long* custom = (!numbers.empty() && !sid.is_null()) ? numbers.find(py_str(sid)) : nullptr;
        if (custom) {
            if (!row.has("_num_own")) row.set("_num_own", row.get("num"));
            row.set("num", static_cast<int64_t>(*custom));
        } else if (row.has("_num_own")) {
            Json own = row.get("_num_own");
            row.erase("_num_own");
            row.set("num", own);
        }
    }
}

// ---- nerd.py: text the options are typed as
// ---------------------------------------------------------------------------------------
inline std::vector<std::string> py_splitlines(const std::string& s) {
    std::vector<std::string> out;
    std::vector<char32_t> cur;
    auto cps = to_cps(s);
    bool any = false;
    for (size_t i = 0; i < cps.size(); i++) {
        char32_t c = cps[i];
        bool brk = c == '\n' || c == '\r' || c == 0x0B || c == 0x0C || c == 0x1C || c == 0x1D || c == 0x1E || c == 0x85 ||
                   c == 0x2028 || c == 0x2029;
        if (!brk) {
            cur.push_back(c);
            any = true;
            continue;
        }
        if (c == '\r' && i + 1 < cps.size() && cps[i + 1] == '\n') i++;
        out.push_back(from_cps(cur));
        cur.clear();
        any = false;
    }
    if (any || !cur.empty()) out.push_back(from_cps(cur));
    return out;
}
inline bool is_refused_option(const std::string& k) {
    static const char* r[] = {"vo",   "wid",    "force-window", "gpu-context", "terminal", "input-ipc-server",
                              "idle", "config", "config-dir",   "include",     "profile",  "player-operation-mode"};
    for (auto x : r)
        if (k == x) return true;
    return false;
}
inline OptionPairs parse_mpv_options(const std::string& text) {
    OptionPairs out;
    bool in_profile = false;
    for (const auto& raw : py_splitlines(text)) {
        std::string line = py_strip(raw);
        if (line.empty() || line[0] == '#') continue;
        if (line[0] == '[') {
            in_profile = py_lower(line) != "[default]";
            continue;
        }
        if (in_profile) continue;
        size_t h = line.find(" #");
        if (h != std::string::npos) {
            line = line.substr(0, h);
            auto c = to_cps(line);
            while (!c.empty() && is_space_cp(c.back())) c.pop_back();
            line = from_cps(c);
        }
        size_t a = 0;
        while (a < line.size() && line[a] == '-') a++;
        line = line.substr(a);
        size_t eq = line.find('=');
        std::string key = py_lower(py_strip(line.substr(0, eq))),
                    value = eq == std::string::npos ? "" : py_strip(line.substr(eq + 1));
        if (value.size() >= 2 && value.front() == value.back() && (value.front() == '"' || value.front() == '\''))
            value = value.substr(1, value.size() - 2);
        bool ok = !key.empty() && std::isalnum(static_cast<unsigned char>(key[0])) && static_cast<unsigned char>(key[0]) < 0x80 &&
                  !std::isupper(static_cast<unsigned char>(key[0]));
        for (unsigned char c : key)
            if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) ok = false;
        if (!ok) continue;
        std::string k2 = replace_all(key, "_", "-");
        if (is_refused_option(k2)) continue;
        out.push_back({k2, eq != std::string::npos ? value : "yes"});
    }
    return out;
}
inline bool is_header_char(char32_t c) {
    return c < 0x80 && (std::isalnum(static_cast<int>(c)) || std::strchr("!#$%&'*+.^_`|~-", static_cast<int>(c)));
}
// 'Name: value' lines (or Name=value), # starting a comment; an ordered dict
inline Json parse_headers(const std::string& text) {
    Json out = Json::object();
    for (const auto& raw : py_splitlines(text)) {
        std::string line = py_strip(raw);
        if (line.empty() || line[0] == '#') continue;
        auto cps = to_cps(line);
        size_t i = 0;
        while (i < cps.size() && is_header_char(cps[i])) i++;
        if (i == 0) continue;
        size_t j = i;
        while (j < cps.size() && is_space_cp(cps[j])) j++;
        if (j >= cps.size() || (cps[j] != ':' && cps[j] != '=')) continue;
        j++;
        while (j < cps.size() && is_space_cp(cps[j])) j++;
        std::string value = py_strip(from_cps(cps, j));
        if (value.empty()) continue;
        out.set(from_cps(cps, 0, i), value);
    }
    return out;
}
inline bool has_ipv4_quad(const std::string& line) {
    std::string f = fold_digits(line);
    size_t n = f.size();
    for (size_t i = 0; i < n; i++) {
        size_t p = i;
        bool ok = true;
        for (int g = 0; g < 4 && ok; g++) {
            size_t s = p;
            while (p < n && f[p] >= '0' && f[p] <= '9') p++;
            if (p == s)
                ok = false;
            else if (g < 3) {
                if (p < n && f[p] == '.')
                    p++;
                else
                    ok = false;
            }
        }
        if (ok) return true;
    }
    return false;
}
inline std::vector<std::string> parse_ifconfig(const std::string& text) {
    std::vector<std::string> out, lines = py_splitlines(text);
    lines.push_back("end: flags=0<>");
    std::string name;
    bool up = false, v4 = false;
    for (const auto& line : lines) {
        auto cps = to_cps(line);
        size_t i = 0;
        while (i < cps.size() && ((cps[i] >= 'a' && cps[i] <= 'z') || (cps[i] >= 'A' && cps[i] <= 'Z') ||
                                  (cps[i] >= '0' && cps[i] <= '9') || cps[i] == '.'))
            i++;
        bool m = false;
        std::string flags;
        if (i > 0 && line.compare(from_cps(cps, 0, i).size(), 8, ": flags=") == 0) {
            size_t k = i + 8, w = k;
            while (w < cps.size() && is_word_cp(cps[w])) w++;
            if (w > k && w < cps.size() && cps[w] == '<') {
                size_t e = w + 1;
                while (e < cps.size() && cps[e] != '>') e++;
                if (e < cps.size()) {
                    m = true;
                    flags = from_cps(cps, w + 1, e);
                }
            }
        }
        if (m) {
            static const char* pre[] = {"utun", "ipsec", "ppp", "tun", "tap", "wg"};
            bool vp = false;
            for (auto p : pre)
                if (starts_with(name, p)) vp = true;
            if (!name.empty() && up && v4 && vp) out.push_back(name);
            name = from_cps(cps, 0, i);
            v4 = false;
            up = false;
            size_t a = 0;
            for (;;) {
                size_t c = flags.find(',', a);
                if (flags.substr(a, c == std::string::npos ? std::string::npos : c - a) == "UP") up = true;
                if (c == std::string::npos) break;
                a = c + 1;
            }
        } else {
            size_t k = 0;
            while (k < cps.size() && is_space_cp(cps[k])) k++;
            if (k > 0 && k + 5 < cps.size() + 0 && from_cps(cps, k, k + 5) == "inet " && k + 5 < cps.size() &&
                !fold_digits(from_cps(cps, k + 5, k + 6)).empty() && fold_digits(from_cps(cps, k + 5, k + 6))[0] >= '0' &&
                fold_digits(from_cps(cps, k + 5, k + 6))[0] <= '9')
                v4 = true;
        }
    }
    return out;
}
inline bool win_vpn_name(const std::string& name) {
    std::string l = lower_ascii(name);
    for (const char* w : {"wireguard", "tailscale", "openvpn", "tap-windows", "wintun", "nordlynx", "proton", "mullvad",
                          "cisco anyconnect", "fortinet", "globalprotect", "zerotier"})
        if (l.find(w) != std::string::npos) return true;
    auto cps = to_cps(l);
    for (size_t i = 0; i + 2 < cps.size(); i++)
        if (cps[i] == 'w' && cps[i + 1] == 'g' && (i == 0 || !is_word_cp(cps[i - 1])) && cps[i + 2] < 0x80 &&
            std::isdigit(static_cast<int>(cps[i + 2])))
            return true;
    return false;
}
inline std::vector<std::string> parse_ipconfig(const std::string& text) {
    std::vector<std::string> out, lines = py_splitlines(text);
    lines.push_back("End adapter end:");
    std::string name;
    bool v4 = false;
    for (const auto& line : lines) {
        auto cps = to_cps(line);
        size_t end = cps.size();
        while (end > 0 && is_space_cp(cps[end - 1])) end--;
        bool ends_colon = end > 0 && cps[end - 1] == ':';
        std::optional<std::string> group;
        if (!cps.empty() && !is_space_cp(cps[0]) && ends_colon) {
            size_t colon = end - 1;
            for (size_t p = 1; p + 9 <= cps.size(); p++)
                if (from_cps(cps, p, p + 9) == " adapter " && colon > p + 9) {
                    group = from_cps(cps, p + 9, colon);
                    break;
                }
            if (!group && colon >= 1) group = from_cps(cps, 0, colon);
        }
        if (group && !starts_with(line, " ")) {
            if (!name.empty() && v4 && win_vpn_name(name)) out.push_back(name);
            name = py_strip(*group);
            v4 = false;
        } else if (line.find("IPv4") != std::string::npos && has_ipv4_quad(line))
            v4 = true;
    }
    return out;
}

inline bool is_home_host(const std::string& host) {
    std::string h = py_strip(host);
    auto cut = [](std::string s) {
        size_t a = 0, b = s.size();
        while (a < b && (s[a] == '[' || s[a] == ']')) a++;
        while (b > a && (s[b - 1] == '[' || s[b - 1] == ']')) b--;
        return s.substr(a, b - a);
    };
    h = cut(h);
    while (!h.empty() && h.back() == '.') h.pop_back();
    h = py_lower(h);
    if (h.empty()) return false;
    auto ip = ip_parse(h.substr(0, h.find('%')));
    if (!ip) {
        if (h == "localhost" || h == "fritz.box") return true;
        for (const char* suf : {".local", ".lan", ".home", ".internal", ".home.arpa", ".localdomain"})
            if (ends_with(h, suf)) return true;
        return h.find('.') == std::string::npos;
    }
    return ip_is_private(*ip) || ip_is_loopback(*ip) || ip_is_link_local(*ip);
}
inline bool is_own_file(const std::string& url) {
    std::string u = py_strip(url);
    if (u.empty()) return false;
    std::string l = py_lower(u);
    if (starts_with(l, "file:")) return true;
    if (u.find("://") != std::string::npos) return false;
    for (const char* s :
         {"http:", "https:", "rtmp:", "rtmps:", "rtsp:", "udp:", "rtp:", "srt:", "mms:", "mmsh:", "tcp:", "hls:", "ftp:", "dvb:"})
        if (starts_with(l, s)) return false;
    return true;
}
inline bool is_lan_url(const std::string& url) {
    if (is_own_file(url)) return true;
    auto p = py_urlsplit(url);
    if (!p) return false;
    return is_home_host(py_hostname(p->netloc));
}
inline bool is_box_kind(const std::string& k) {
    return k == "enigma2" || k == "tvheadend" || k == "hdhomerun";
}
inline bool is_local_stream(const std::string& url, const std::string& kind) {
    return is_box_kind(kind) || is_lan_url(url);
}
inline bool is_loopback_url(const std::string& url) {
    std::string host;
    if (url.find("://") != std::string::npos) {
        auto p = py_urlsplit(url);
        if (!p) throw std::runtime_error("ValueError");
        host = py_hostname(p->netloc);
    }
    return host == "localhost" || host == "::1" || starts_with(host, "127.");
}
#ifdef _WIN32
// The network adapters that are up on Windows: {name as the user sees it, make and model}
inline std::vector<std::pair<std::string, std::string>> win_up_adapters() {
    std::vector<std::pair<std::string, std::string>> out;
    ULONG size = 0;
    const ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    GetAdaptersAddresses(AF_UNSPEC, flags, nullptr, nullptr, &size);
    if (size == 0) return out;
    std::vector<char> buf(size);
    auto* a = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data());
    if (GetAdaptersAddresses(AF_UNSPEC, flags, nullptr, a, &size) != NO_ERROR) return out;
    auto utf8 = [](const wchar_t* w) {
        if (!w) return std::string();
        int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
        std::string s(n > 1 ? static_cast<size_t>(n - 1) : 0, '\0');
        if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
        return s;
    };
    for (; a; a = a->Next)
        if (a->OperStatus == IfOperStatusUp) out.push_back({utf8(a->FriendlyName), utf8(a->Description)});
    return out;
}
#endif
inline bool iface_is_up(const std::string& name) {
#ifdef _WIN32
    for (const auto& a : win_up_adapters())
        if (a.first == name) return true;
    return false;
#else
    std::ifstream f("/sys/class/net/" + name + "/operstate");
    if (!f) return false;
    std::string s;
    std::getline(f, s, '\0');
    return py_strip(s) != "down";
#endif
}
inline bool vpn_name(const std::string& n) {
    std::string l = lower_ascii(n);
    for (const char* p : {"wg", "tun", "tap", "ppp", "ipsec", "tailscale", "nordlynx", "proton", "mullvad", "utun", "zt"})
        if (starts_with(l, p)) return true;
    return false;
}
inline std::vector<std::string>& system_tunnels_hook_value() {
    static std::vector<std::string> v;
    return v;
}
// What the system says is a VPN that is up (Linux: sysfs). On macOS and Windows the Qt layer asks ifconfig / ipconfig.
inline std::vector<std::string> active_tunnels() {
    std::vector<std::string> out;
#ifdef _WIN32
    // Windows names its adapters with words, not wg0 / tun0: a VPN is found by its name or by its make (WireGuard, Wintun,
    // TAP-Windows ...)
    for (const auto& a : win_up_adapters()) {
        std::string n = lower_ascii(a.first), d = lower_ascii(a.second);
        bool vpn = vpn_name(n);
        for (const char* w : {"wireguard", "wintun", "tap-windows", "openvpn", "tailscale", "nordlynx", "mullvad", "proton",
                              "zerotier", "private internet access", "vpn"})
            if (n.find(w) != std::string::npos || d.find(w) != std::string::npos) vpn = true;
        if (vpn) out.push_back(a.first);
    }
    return out;
#else
    if (struct if_nameindex* ni = if_nameindex()) {
        for (auto* p = ni; p->if_index; p++) {
            std::string n = p->if_name;
            if (vpn_name(n) && iface_is_up(n)) out.push_back(n);
        }
        if_freenameindex(ni);
    }
    return out;
#endif
}
inline std::vector<std::string> vpn_interfaces(const std::vector<std::string>* names = nullptr) {
    if (!names) return active_tunnels();
    std::vector<std::string> out;
    for (auto& n : *names)
        if (vpn_name(n) && iface_is_up(n)) out.push_back(n);
    return out;
}

// ---- nerd.py: the profile
// ---------------------------------------------------------------------------------------------------------
inline const char* const DEFAULT_UA = "dopeIPTV/1.0";
inline const char* ua_preset(const std::string& name) {
    static const std::pair<const char*, const char*> p[] = {
        {"vlc", "VLC/3.0.21 LibVLC/3.0.21"},
        {"kodi", "Kodi/21.1 (X11; Linux x86_64) App_Bitness/64 Version/21.1-(21.1.0)-Git:20240804"},
        {"tivimate", "TiviMate/5.1.6 (Android 12)"},
        {"smarters", "IPTVSmartersPlayer"},
        {"ffmpeg", "Lavf/60.16.100"},
        {"mag",
         "Mozilla/5.0 (QtEmbedded; U; Linux; C) AppleWebKit/533.3 (KHTML, like Gecko) MAG200 stbapp ver: 2 rev: 250 Safari/533.3"},
        {"enigma2", "Enigma2 HbbTV/1.1.1 (+PVR+RTSP+DL;OpenATV;;;)"},
        {"chrome",
         "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36"}};
    for (auto& e : p)
        if (name == e.first) return e.second;
    return nullptr;
}
inline std::string expand_user(const std::string& p) {
    if (p == "~" || starts_with(p, "~/")) {
        std::string h = plat::home_env();
        if (!h.empty()) return h + p.substr(1);
    }
    return p;
}
inline std::optional<std::string> read_text_file(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return std::nullopt;
    struct stat st {};
    if (stat(path.c_str(), &st) != 0 || S_ISDIR(st.st_mode)) return std::nullopt;
    std::stringstream ss;
    ss << f.rdbuf();
    return utf8_lossy(ss.str());
}
struct Nerd {
    const Settings* s = nullptr;
    std::string get(const std::string& key, const std::string& def = "") const { return s ? s->get(key, def) : def; }
    bool flag(const std::string& key, bool def = false) const {
        std::string l = py_lower(py_strip(get(key, def ? "true" : "false")));
        return l == "1" || l == "true" || l == "yes" || l == "on";
    }
    long long num(const std::string& key, long long def) const {
        auto f = py_float(Json(get(key, std::to_string(def))));
        if (!f || std::isnan(*f)) return def;
        if (std::isinf(*f)) throw std::runtime_error("OverflowError");
        return static_cast<long long>(*f);
    }
    bool on() const { return flag("nerd_enabled"); }
    std::string user_agent(const Json& source = Json()) const {
        Json src = on() ? source.get("user_agent") : Json();
        std::string ua = py_strip(py_str(or_(src, Json(on() ? get("nerd_user_agent") : ""))));
        if (const char* p = ua_preset(ua)) ua = p;
        return ua.empty() ? DEFAULT_UA : ua;
    }
    Json headers(const Json& source = Json()) const {
        if (!on()) return Json::object();
        Json out = parse_headers(get("nerd_headers"));
        std::string ref = py_strip(get("nerd_referer"));
        Json own = parse_headers(py_str(or_(source.get("headers"), Json(""))));
        for (auto& kv : own.members()) out.set(kv.first, kv.second);
        ref = py_strip(py_str(or_(source.get("referer"), Json(ref))));
        if (!ref.empty()) out.set("Referer", ref);
        return out;
    }
    std::string proxy(const Json& source = Json(), const std::string& url = "") const {
        if (!on() || is_loopback_url(url)) return "";
        std::string src = py_strip(py_str(or_(source.get("proxy"), Json(""))));
        std::string l = py_lower(src);
        if (l == "direct" || l == "none" || l == "off") return "";
        if (src.empty() && source.get("_kind").is_string() && is_box_kind(source.get("_kind").str())) return "";
        return src.empty() ? py_strip(get("nerd_proxy")) : src;
    }
    Cap hls_cap() const {
        return on() ? cap_of(Json(get("nerd_hls_quality")), Json(static_cast<int64_t>(num("nerd_hls_max_kbps", 0)))) : Cap{};
    }
    OptionPairs core_options(bool picker = true) const {
        OptionPairs out;
        if (!on()) return out;
        std::string conf = py_strip(get("nerd_mpv_config_dir"));
        if (!conf.empty()) {
            std::string dir = expand_user(conf);
            std::string path = (!dir.empty() && dir.back() == '/') ? dir + "mpv.conf" : dir + "/mpv.conf";
            if (auto t = read_text_file(path))
                for (auto& p : parse_mpv_options(*t)) out.push_back(p);
        }
        for (auto& p : parse_mpv_options(get("nerd_mpv_options"))) out.push_back(p);
        long long timeout = num("nerd_net_timeout", 0);
        if (timeout > 0) out.push_back({"network-timeout", std::to_string(timeout)});
        long long recon = num("nerd_reconnect_max", 0);
        if (recon > 0)
            out.push_back(
                {"demuxer-lavf-o",
                 "reconnect=1,reconnect_streamed=1,reconnect_on_network_error=1,reconnect_delay_max=" + std::to_string(recon)});
        std::vector<std::string> spdif;
        {
            std::string v = get("nerd_spdif");
            size_t a = 0;
            for (;;) {
                size_t c = v.find(',', a);
                std::string t = v.substr(a, c == std::string::npos ? std::string::npos : c - a);
                std::string st = py_strip(t);
                if (st == "ac3" || st == "eac3" || st == "dts" || st == "dts-hd" || st == "truehd") spdif.push_back(st);
                if (c == std::string::npos) break;
                a = c + 1;
            }
        }
        if (!spdif.empty()) out.push_back({"audio-spdif", join(spdif, ",")});
        std::vector<std::string> shaders;
        {
            auto cps = to_cps(get("nerd_shaders"));
            std::vector<char32_t> cur;
            auto flush = [&] {
                std::string p = py_strip(from_cps(cur));
                if (!p.empty()) shaders.push_back(expand_user(p));
                cur.clear();
            };
            for (auto c : cps) {
                if (c == '\n' || c == ';')
                    flush();
                else
                    cur.push_back(c);
            }
            flush();
        }
        if (!shaders.empty()) out.push_back({"glsl-shaders", join(shaders, ":")});
        std::string sync = py_strip(get("nerd_video_sync"));
        if (!sync.empty()) out.push_back({"video-sync", sync});
        if (flag("nerd_interpolation")) {
            out.push_back({"interpolation", "yes"});
            out.push_back({"tscale", "oversample"});
        }
        long long mb = num("nerd_demux_max_mb", 0);
        if (mb > 0) out.push_back({"demuxer-max-bytes", std::to_string(mb) + "MiB"});
        std::string start = get("nerd_probe", "");
        if (start == "thorough") {
            out.push_back({"demuxer-lavf-analyzeduration", "5"});
            out.push_back({"demuxer-lavf-probesize", "5000000"});
        } else if (start == "instant") {
            out.push_back({"demuxer-lavf-analyzeduration", "0.5"});
            out.push_back({"demuxer-lavf-probesize", "500000"});
        }
        for (auto& p : hls_mpv_options(hls_cap(), picker)) out.push_back(p);
        return out;
    }
    Json stream_options(const Json& source = Json(), const std::string& url = "") const {
        Json hdrs = headers(source);
        std::string ref = hdrs.has("Referer") ? py_str(hdrs.get("Referer")) : "";
        hdrs.erase("Referer");
        Json fields = Json::array();
        for (auto& kv : hdrs.members()) fields.push(Json(kv.first + ": " + py_str(kv.second)));
        Json o = Json::object();
        o.set("user-agent", user_agent(source));
        o.set("http-header-fields", fields);
        o.set("referrer", ref);
        o.set("http-proxy", flag("nerd_proxy_player", true) ? proxy(source, url) : "");
        return o;
    }
    // True when the guard is on and no VPN is up. *tunnels*: how other systems than Linux name theirs (the Qt layer).
    bool vpn_blocks(bool local_source = false, const std::function<std::vector<std::string>()>& tunnels = nullptr) const {
        if (!(on() && flag("nerd_vpn_guard"))) return false;
        if (local_source && !flag("nerd_vpn_lan")) return false;
        std::string name = py_strip(get("nerd_vpn_iface"));
        if (!name.empty()) {
            if (!tunnels) return !iface_is_up(name);
            for (auto& t : tunnels())
                if (py_lower(t).find(py_lower(name)) != std::string::npos) return false;
            return true;
        }
        return (tunnels ? tunnels() : vpn_interfaces()).empty();
    }
    bool blocks_stream(const std::string& url, const std::string& kind) const {
        if (is_own_file(url)) return false;
        try {
            return vpn_blocks(is_local_stream(url, kind));
        } catch (const std::exception&) {
            return false;
        }
    }
};

// ---- nerd_lists.py
// --------------------------------------------------------------------------------------------------------------- A channel name
// as service-name picons spell it (SNP): lower case, accents off, & + * written out, nothing but letters and digits
inline std::string snp_name(const std::string& name) {
    std::string s;
    for (char32_t c : to_cps(name)) {
        if (c < 0x80) {
            s += static_cast<char>(std::tolower(static_cast<int>(c)));
            continue;
        }
        unsigned lo = 0, hi = NFKD_ASCII_COUNT;
        while (lo < hi) {
            unsigned mid = (lo + hi) / 2;
            if (NFKD_ASCII[mid].cp < c)
                lo = mid + 1;
            else
                hi = mid;
        }
        if (lo < NFKD_ASCII_COUNT && NFKD_ASCII[lo].cp == c)
            for (const char* p = NFKD_ASCII[lo].s; *p; p++) s += static_cast<char>(std::tolower(static_cast<unsigned char>(*p)));
    }
    s = replace_all(replace_all(replace_all(s, "&", "and"), "+", "plus"), "*", "star");
    std::string o;
    for (char c : s)
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) o += c;
    return o;
}
inline std::vector<std::string> picon_names(const Json& row) {
    std::vector<std::string> names;
    std::string key = py_str(or_(row.get("_key"), Json("")));
    std::vector<std::string> parts;
    size_t a = 0;
    for (;;) {
        size_t c = key.find(':', a);
        parts.push_back(key.substr(a, c == std::string::npos ? std::string::npos : c - a));
        if (c == std::string::npos) break;
        a = c + 1;
    }
    if (parts.size() >= 10 && py_isdigit_str(parts[0])) {
        parts.resize(10);
        parts[0] = "1";
        std::string s = join(parts, "_");
        size_t x = 0, y = s.size();
        while (x < y && s[x] == '_') x++;
        while (y > x && s[y - 1] == '_') y--;
        names.push_back(upper_ascii(s.substr(x, y - x)));
    }
    std::string snp = snp_name(py_str(or_(row.get("name"), Json(""))));
    if (!snp.empty()) {
        names.push_back(snp);
        if (ends_with(snp, "hd") && snp.size() > 2) names.push_back(snp.substr(0, snp.size() - 2));
    }
    return names;
}
// {file name without extension, lower case: path} of a picon folder
inline std::map<std::string, std::string> picon_index(const std::string& folder_in) {
    std::map<std::string, std::string> by_name;
    std::string folder = expand_user(folder_in);
    struct stat st {};
    if (stat(folder.c_str(), &st) != 0) return by_name;
    DIR* d = opendir(folder.c_str());
    if (!d) return by_name;
    while (struct dirent* e = readdir(d)) {
        std::string n = e->d_name;
        if (n == "." || n == "..") continue;
        size_t dot = n.rfind('.');
        size_t lead = 0;
        while (lead < n.size() && n[lead] == '.') lead++;
        std::string stem = n, ext;
        if (dot != std::string::npos && dot > lead) {
            stem = n.substr(0, dot);
            ext = n.substr(dot);
        }
        std::string le = py_lower(ext);
        if (le != ".png" && le != ".svg" && le != ".webp" && le != ".jpg") continue;
        std::string path = (!folder.empty() && folder.back() == '/') ? folder + n : folder + "/" + n;
        struct stat fs {};
        if (stat(path.c_str(), &fs) != 0 || !S_ISREG(fs.st_mode)) continue;
        by_name.emplace(py_lower(stem), path);
    }
    closedir(d);
    return by_name;
}
inline std::vector<std::pair<std::string, std::string>> epg_map(const Nerd& n, const std::string& pid) {
    std::vector<std::pair<std::string, std::string>> out;
    if (!(n.on() && !pid.empty())) return out;
    std::string raw = n.get("nerd_epg_map_" + pid);
    auto data = Json::parse(raw.empty() ? "{}" : raw);
    if (!data || !data->is_object()) return out;
    for (auto& kv : data->members()) {
        bool found = false;
        for (auto& o : out)
            if (o.first == kv.first) {
                o.second = py_str(kv.second);
                found = true;
            }
        if (!found) out.push_back({kv.first, py_str(kv.second)});
    }
    return out;
}
inline void set_epg_map(Settings& s, const std::string& pid, const Json& stream_id, const std::string& epg_id) {
    std::string key = "nerd_epg_map_" + pid, raw = s.get(key, "");
    auto parsed = Json::parse(raw.empty() ? "{}" : raw);
    Json data = (parsed && parsed->is_object()) ? *parsed : Json::object();
    if (!epg_id.empty())
        data.set(py_str(stream_id), epg_id);
    else
        data.erase(py_str(stream_id));
    s.set(key, data.dump());
}
inline void decorate(std::vector<Json>& rows, const Nerd& n, const std::string& pid, bool windows = false) {
    NumMap numbers = (pid.empty() || !n.on()) ? NumMap{} : chno_stored(n.s, pid);
    chno_apply(rows, pid, numbers);
    if (!n.on() || rows.empty()) return;
    std::string folder = py_strip(n.get("nerd_picon_dir"));
    auto index = folder.empty() ? std::map<std::string, std::string>{} : picon_index(folder);
    bool override_ = n.flag("nerd_picon_override");
    auto mapping = epg_map(n, pid);
    if (index.empty() && mapping.empty()) return;
    for (auto& row : rows) {
        if (!index.empty() && (override_ || !row.get("stream_icon").truthy())) {
            for (auto& name : picon_names(row)) {
                auto it = index.find(py_lower(name));
                if (it != index.end()) {
                    row.set("stream_icon", windows ? plat::file_url(it->second) : it->second);
                    break;
                }
            }
        }
        if (!mapping.empty()) {
            std::string sid = py_str(row.get("stream_id"));
            const std::string* mapped = nullptr;
            for (auto& m : mapping)
                if (m.first == sid) mapped = &m.second;
            if (mapped && !mapped->empty()) {
                if (!row.has("_epg_own")) row.set("_epg_own", py_str(or_(row.get("epg_channel_id"), Json(""))));
                row.set("epg_channel_id", *mapped);
            }
        }
    }
}
inline std::string udpxy_url(const std::string& url, const Nerd& n, const Json& source = Json()) {
    if (url.empty()) return url;
    std::string l = py_lower(url);
    if (!starts_with(l, "udp://") && !starts_with(l, "rtp://")) return url;
    if (!n.on()) return url;
    std::string proxy = py_strip(py_str(or_(or_(source.get("udpxy"), Json(n.get("nerd_udpxy"))), Json(""))));
    while (!proxy.empty() && proxy.back() == '/') proxy.pop_back();
    if (proxy.empty()) return url;
    if (proxy.find("://") == std::string::npos) proxy = "http://" + proxy;
    auto u = py_urlsplit(url);
    if (!u) throw std::runtime_error("ValueError");
    size_t a = 0;
    while (a < u->netloc.size() && u->netloc[a] == '@') a++;
    std::string target = u->netloc.substr(a);
    if (target.empty()) return url;
    return proxy + "/" + lower_ascii(u->scheme) + "/" + target;
}

}  // namespace arm
