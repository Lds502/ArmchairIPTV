// The pure parts of the Stalker/Ministra portal client (providers/stalker.py): the addresses to try, MAC and cmd tidying, dates,
// and the rows a portal's answers become. The calls themselves (HTTP, token, paging, the link cache) are the Qt layer's.
#pragma once
#include <cmath>
#include <functional>
#include <map>
#include "box_logic.h"
#include "ipaddr.h"
#include "time_parse.h"

namespace arm {

// ---- addresses -------------------------------------------------------------------------------------------------------------
inline const char* const API_TAILS[] = {"/portal.php", "/server/load.php"};
inline std::string rstrip_chars(std::string s, char c) {
    while (!s.empty() && s.back() == c) s.pop_back();
    return s;
}
inline bool ends_with_ci(const std::string& s, const std::string& tail) {
    return s.size() >= tail.size() && lower_ascii(s.substr(s.size() - tail.size())) == tail;
}

inline std::vector<std::string> portal_endpoints(const std::string& url) {
    std::string s = py_strip(url);
    if (s.empty()) return {};
    if (s.find("://") == std::string::npos) s = "http://" + s;
    auto parts = py_urlsplit(s);
    if (!parts || parts->netloc.empty()) return {};
    std::string origin = parts->scheme + "://" + parts->netloc;
    std::string path = rstrip_chars(parts->path, '/');
    std::vector<std::string> out;
    bool tailed = false;
    for (const char* tail : API_TAILS) {
        if (ends_with_ci(path, tail)) {
            out.push_back(origin + path);
            path = path.substr(0, path.size() - std::string(tail).size());
            tailed = true;
            break;
        }
    }
    if (!tailed) {  // the box's own page: /c, /c/index.html
        for (size_t i = 0; i + 1 < path.size(); i++) {
            if (path[i] == '/' && std::tolower(static_cast<unsigned char>(path[i + 1])) == 'c') {
                std::string rest = path.substr(i + 2);
                if (rest.empty() || (rest[0] == '/' && rest.find('/', 1) == std::string::npos)) {
                    path = path.substr(0, i);
                    break;
                }
            }
        }
    }
    path = rstrip_chars(path, '/');
    std::vector<std::string> bases;
    if (ends_with_ci(path, "/stalker_portal"))
        bases = {path, path.substr(0, path.size() - 15)};
    else
        bases = {path, path + "/stalker_portal"};
    for (auto& base : bases)
        for (const char* tail : API_TAILS) {
            std::string e = origin + base + tail;
            if (std::find(out.begin(), out.end(), e) == out.end()) out.push_back(e);
        }
    return out;
}
inline std::string api_base(const std::string& endpoint) {
    for (const char* tail : API_TAILS)
        if (ends_with(endpoint, tail)) return endpoint.substr(0, endpoint.size() - std::string(tail).size());
    return rstrip_chars(endpoint, '/');
}
inline std::string normalize_mac(const std::string& mac) {
    std::string digits;
    for (char c : mac)
        if (std::isxdigit(static_cast<unsigned char>(c))) digits += c;
    // (a byte above 0x7F is never a hex digit, so scanning bytes is the same as scanning characters)
    if (digits.size() != 12) return upper_ascii(py_strip(mac));
    std::string o;
    for (size_t i = 0; i < 12; i += 2) {
        if (i) o += ':';
        o += digits.substr(i, 2);
    }
    return upper_ascii(o);
}
inline std::string strip_cmd(const Json& cmd) {
    std::string s = py_strip(py_str(or_(cmd, Json(""))));
    size_t sp = s.find(' ');
    if (sp != std::string::npos) {
        std::string head = s.substr(0, sp), rest = s.substr(sp + 1);
        if (!rest.empty() && head.find("://") == std::string::npos) s = py_strip(rest);
    }
    return s;
}
inline std::string strip_cmd(const std::string& cmd) {
    return strip_cmd(Json(cmd));
}
inline bool direct_url(const std::string& s) {
    auto p = py_urlsplit(s);
    if (!p) return false;
    std::string host = py_hostname(p->netloc);
    return (p->scheme == "http" || p->scheme == "https") && !(host.empty() || host == "localhost" || host == "127.0.0.1");
}

// ---- small converters -----------------------------------------------------------------------------------------------------
inline bool py_isdigit_str(const std::string& s) {
    if (s.empty()) return false;
    std::string f = fold_digits(s);
    return std::all_of(f.begin(), f.end(), [](char c) { return c >= '0' && c <= '9'; });
}
// int(s) of a string of digits (any script), as JSON: beyond 64 bits it is kept as its digits
inline Json digits_json(const std::string& s) {
    return Json::big(fold_digits(s));
}
inline long long sat_int(const std::string& s) {
    Json j = digits_json(s);
    return j.integer();
}
inline std::string st_text(const Json& v) {
    return v.is_null() ? "" : py_strip(py_str(v));
}
inline long long clamp_ll(double f) {
    return f >= 9.2e18 ? INT64_MAX : f <= -9.2e18 ? INT64_MIN : static_cast<long long>(f);
}
inline long long st_int(const Json& v) {
    auto f = py_float(Json(py_strip(py_str(v))));
    return (f && !std::isnan(*f) && !std::isinf(*f)) ? clamp_ll(*f) : 0;
}
inline double st_float(const Json& v) {
    auto f = py_float(Json(py_strip(py_str(v))));
    return (f && !std::isnan(*f) && !std::isinf(*f)) ? *f : 0.0;
}
inline bool st_flag(const Json& v) {
    std::string l = py_lower(py_strip(py_str(v)));
    return l == "1" || l == "true" || l == "yes" || l == "on";
}
inline Json st_id(const Json& v) {
    std::string s = v.is_null() ? "" : py_strip(py_str(v));
    if (s.empty()) return Json();
    if (py_isdigit_str(s)) return digits_json(s);
    return Json(s);
}
inline std::vector<long long> st_numbers(const Json& v) {
    std::vector<long long> o;
    if (!v.is_array()) return o;
    for (const auto& x : v.items()) {
        long long n = st_int(x);
        if (n > 0) o.push_back(n);
    }
    return o;
}
inline Json numbers_json(const std::vector<long long>& n) {
    Json a = Json::array();
    for (auto x : n) a.push(Json(static_cast<int64_t>(x)));
    return a;
}
inline std::string b64_encode(const std::string& in) {
    static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    size_t i = 0;
    for (; i + 2 < in.size(); i += 3) {
        unsigned n = (static_cast<unsigned char>(in[i]) << 16) | (static_cast<unsigned char>(in[i + 1]) << 8) |
                     static_cast<unsigned char>(in[i + 2]);
        o += t[n >> 18];
        o += t[(n >> 12) & 63];
        o += t[(n >> 6) & 63];
        o += t[n & 63];
    }
    if (i + 1 == in.size()) {
        unsigned n = static_cast<unsigned char>(in[i]) << 16;
        o += t[n >> 18];
        o += t[(n >> 12) & 63];
        o += "==";
    } else if (i + 2 == in.size()) {
        unsigned n = (static_cast<unsigned char>(in[i]) << 16) | (static_cast<unsigned char>(in[i + 1]) << 8);
        o += t[n >> 18];
        o += t[(n >> 12) & 63];
        o += t[(n >> 6) & 63];
        o += '=';
    }
    return o;
}
// a portal time as unix time (read as UTC); nullopt for none
inline std::optional<long long> utc_stamp(const Json& value) {
    std::string s = py_strip(value.truthy() ? py_str(value) : "");
    if (py_isdigit_str(s)) {
        long long n = sat_int(s);
        return n ? std::optional<long long>(n) : std::nullopt;
    }
    for (const char* fmt : {"%Y-%m-%d %H:%M:%S", "%Y-%m-%d %H:%M", "%Y-%m-%d"}) {
        auto t = py_strptime(s, fmt, false);
        if (t) return timegm_of(*t);
    }
    return std::nullopt;
}
inline std::optional<long long> expiry(const Json& value) {
    std::string s = py_strip(value.truthy() ? py_str(value) : "");
    if (py_isdigit_str(s)) {
        long long n = sat_int(s);
        return n > 100000000LL ? std::optional<long long>(n) : std::nullopt;
    }
    for (const char* fmt : {"%Y-%m-%d %H:%M:%S", "%Y-%m-%d %H:%M", "%Y-%m-%d", "%d.%m.%Y %H:%M", "%d.%m.%Y", "%d/%m/%Y",
                            "%B %d, %Y, %I:%M %p", "%B %d, %Y %I:%M %p", "%B %d, %Y", "%b %d, %Y", "%d %B %Y"}) {
        auto t = py_strptime(s, fmt, true);
        if (!t) continue;
        std::tm tm{};
        tm.tm_year = t->Y - 1900;
        tm.tm_mon = t->m - 1;
        tm.tm_mday = t->d;
        tm.tm_hour = t->H;
        tm.tm_min = t->M;
        tm.tm_sec = t->S;
        tm.tm_isdst = -1;
        std::tm want = tm;
        std::time_t r = std::mktime(&tm);
        if (r == static_cast<std::time_t>(-1)) {  // -1 is also the answer for 23:59:59 on 1969-12-31 in UTC
            std::tm back{};
            if (!localtime_r(&r, &back) || back.tm_year != want.tm_year || back.tm_mon != want.tm_mon ||
                back.tm_mday != want.tm_mday || back.tm_hour != want.tm_hour)
                continue;
        }
        // Python works the zone out from the day before and the day after, which for the last day of year 9999 (east of UTC)
        // leaves its range
        if (t->Y == 9999 && t->m == 12 && t->d == 31 && (static_cast<long long>(r) - timegm_of(*t)) < 0) continue;
        return static_cast<long long>(r);
    }
    return std::nullopt;
}
inline std::string st_local(long long stamp) {
    if (stamp > 400000000000LL || stamp < -100000000000LL) return "";
    std::tm tm{};
    std::time_t t = static_cast<std::time_t>(stamp);
    if (!localtime_r(&t, &tm) || tm.tm_year + 1900 < 1000 || tm.tm_year + 1900 > 9999) return "";
    char b[32];
    std::strftime(b, sizeof b, "%Y-%m-%d %H:%M:%S", &tm);
    return b;
}
inline std::string st_hms(long long secs) {
    return secs <= 0 ? "" : hms3(secs);
}
inline std::string st_container(const Json& cmd) {
    std::string path = strip_cmd(cmd);
    path = path.substr(0, path.find('?'));
    std::string ext = path.find('.') != std::string::npos ? py_lower(path.substr(path.rfind('.') + 1)) : "";
    static const char* exts[] = {"mkv", "mp4", "avi", "mov", "m4v", "webm", "ts", "flv"};
    for (auto e : exts)
        if (ext == e) return ext;
    return "mp4";
}
inline std::string st_rating(const Json& row) {
    for (const char* key : {"rating_imdb", "rating_kinopoisk", "rating"}) {
        std::string s = py_strip(py_str(or_(row.get(key), Json(""))));
        if (st_float(Json(s)) > 0) return s;
    }
    return "";
}
inline std::string episode_key(const std::string& series, long long season, long long num) {
    // base * 10**7 + season * 10**4 + num, in whatever size the series id has
    auto big = [](__int128 v) {
        bool neg = v < 0;
        if (neg) v = -v;
        std::string o;
        do {
            o += static_cast<char>('0' + static_cast<int>(v % 10));
            v /= 10;
        } while (v);
        if (neg) o += '-';
        std::reverse(o.begin(), o.end());
        return o;
    };
    long long k = std::min(season, 999LL) * 10000LL + std::min(num, 9999LL);
    if (!py_isdigit_str(series)) return big(static_cast<__int128>(crc32_of(series) & 0x7FFFFFFFu) * 10000000 + k);
    std::string d = fold_digits(series);
    size_t a = 0;
    while (a + 1 < d.size() && d[a] == '0') a++;
    d = d.substr(a);
    if (d.size() <= 28) {
        __int128 b = 0;
        for (char c : d) b = b * 10 + (c - '0');
        return big(b * 10000000 + k);
    }
    std::string sa = d + "0000000";
    if (k >= 0) {
        char pad[40];
        std::snprintf(pad, sizeof pad, "%07lld", k);
        return d + pad;
    }
    // a negative season: take it off the digits by hand (a has 36 digits or more, k at most 19)
    std::string b = std::to_string(static_cast<unsigned long long>(-(k + 1)) + 1ULL);
    int borrow = 0;
    for (size_t i = 0; i < sa.size(); i++) {
        size_t ai = sa.size() - 1 - i;
        int x = (sa[ai] - '0') - borrow - (i < b.size() ? b[b.size() - 1 - i] - '0' : 0);
        borrow = x < 0;
        if (x < 0) x += 10;
        sa[ai] = static_cast<char>('0' + x);
    }
    size_t z = 0;
    while (z + 1 < sa.size() && sa[z] == '0') z++;
    return sa.substr(z);
}
inline bool is_season(const Json& row, const std::string& series_id) {
    if (st_flag(row.get("is_season"))) return true;
    return !st_numbers(row.get("series")).empty() && !st_flag(row.get("is_series")) && py_str(row.get("id")) != series_id;
}
inline bool is_episode(const Json& row) {
    return st_flag(row.get("is_episode")) || row.has("series_number");
}
inline long long archive_days(const Json& ch) {
    bool any = false;
    for (const char* k : {"tv_archive", "archive", "enable_tv_archive"})
        if (st_flag(ch.get(k))) any = true;
    if (!any) return 0;
    double hours = st_float(ch.get("tv_archive_duration"));
    return hours > 0 ? std::max(1LL, static_cast<long long>(std::ceil(hours / 24))) : 1;
}
// the "position:0 media_len:3600" options a MAG cmd may carry after its address
inline std::string drop_mag_options(const std::string& s) {
    auto cps = to_cps(s);
    size_t n = cps.size();
    auto is_name = [](char32_t c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; };
    for (size_t i = 0; i < n; i++) {
        size_t p = i;
        bool any = false;
        for (;;) {
            size_t q = p;
            if (!(q < n && is_space_cp(cps[q]))) break;
            while (q < n && is_space_cp(cps[q])) q++;
            size_t w = q;
            while (w < n && is_name(cps[w])) w++;
            if (w == q || w >= n || cps[w] != ':') break;
            w++;
            if (w + 1 < n + 0 && cps[w] == '/' && cps[w + 1] == '/') break;
            while (w < n && !is_space_cp(cps[w])) w++;
            p = w;
            any = true;
        }
        if (any) {
            size_t e = p;
            while (e < n && is_space_cp(cps[e])) e++;
            if (e == n) return from_cps(cps, 0, i);
        }
    }
    return s;
}
inline bool looks_like_url(const std::string& s) {
    size_t c = s.find(':');
    if (c == std::string::npos || c == 0 || s.compare(c, 3, "://") != 0) return false;
    if (!std::isalpha(static_cast<unsigned char>(s[0])) || static_cast<unsigned char>(s[0]) >= 0x80) return false;
    for (size_t i = 1; i < c; i++) {
        unsigned char ch = static_cast<unsigned char>(s[i]);
        if (!(std::isalnum(ch) || ch == '+' || ch == '.' || ch == '-') || ch >= 0x80) return false;
    }
    auto rest = to_cps(s.substr(c + 3));
    if (rest.empty()) return false;
    for (auto cp : rest)
        if (is_space_cp(cp)) return false;
    return true;
}
inline std::string archive_address(const Json& answer) {
    Json got = answer.is_object() ? answer.get("cmd") : answer;
    std::string s = strip_cmd(got.is_string() ? got : Json(""));
    s = py_strip(drop_mag_options(s));
    s = replace_all(s, " ", "%20");
    return looks_like_url(s) ? s : "";
}
inline std::vector<std::string> archive_cmds(const Json& row) {
    std::vector<std::string> out;
    std::string own = st_text(row.get("cmd"));
    if (!own.empty()) out.push_back(own);
    for (const std::string& ident : {st_text(row.get("id")), st_text(row.get("real_id"))}) {
        std::string cmd = "auto /media/" + ident + ".mpg";
        if (!ident.empty() && std::find(out.begin(), out.end(), cmd) == out.end()) out.push_back(cmd);
    }
    return out;
}
inline std::vector<Json> archive_rows(const std::vector<Json>& rows) {
    struct R {
        long long start, stop;
        Json row;
    };
    std::vector<R> out;
    for (const auto& p : rows) {
        if (!p.is_object()) throw std::runtime_error("AttributeError");
        long long start = st_int(p.get("start_timestamp"));
        if (!start) {
            auto u = utc_stamp(p.get("time"));
            start = u ? *u : 0;
        }
        if (start <= 0) continue;
        long long stop = st_int(p.get("stop_timestamp"));
        if (!stop) {
            auto u = utc_stamp(p.get("time_to"));
            stop = u ? *u : start + st_int(p.get("duration"));
        }
        out.push_back({start, stop, p});
    }
    std::stable_sort(out.begin(), out.end(), [](const R& a, const R& b) { return a.start < b.start; });
    for (size_t i = 0; i + 1 < out.size(); i++)
        if (out[i].stop <= out[i].start) out[i].stop = out[i + 1].start;
    std::vector<Json> res;
    for (auto& r : out) {
        if (r.stop <= r.start) continue;
        Json o = Json::object();
        o.set("start", static_cast<int64_t>(r.start));
        o.set("stop", static_cast<int64_t>(r.stop));
        o.set("row", r.row);
        res.push_back(o);
    }
    return res;
}
inline Json pick_programme(const std::vector<Json>& rows, double start, std::optional<double> stop) {
    if (stop && *stop > start) {
        Json best;
        double most = 0.0;
        for (const auto& r : rows) {
            double overlap = std::min(*stop, r.get("stop").number()) - std::max(start, r.get("start").number());
            if (overlap > most) {
                best = r;
                most = overlap;
            }
        }
        return best;
    }
    for (const auto& r : rows)
        if (r.get("start").number() <= start && start < r.get("stop").number()) return r;
    return Json();
}

// ---- rows ----------------------------------------------------------------------------------------------------------------
// The portal's root decides where a relative picture is fetched from.
struct PortalRoot {
    std::string root;
    std::string image(const Json& value) const {
        std::string s = py_strip(py_str(or_(value, Json(""))));
        if (s.empty() || s.find("://") != std::string::npos) return s;
        if (starts_with(s, "/")) {
            auto p = py_urlsplit(root);
            if (!p) throw std::runtime_error("ValueError");
            return p->scheme + "://" + p->netloc + s;
        }
        return root + "/" + s;
    }
    std::string logo(const Json& value) const {
        std::string s = py_strip(py_str(or_(value, Json(""))));
        if (!s.empty() && s.find('/') == std::string::npos) return root + "/misc/logos/320/" + s;
        return image(Json(s));
    }
};
inline std::vector<Json> st_categories(const Json& js) {
    Json rows = js.is_object() ? js.get("data") : js;
    std::vector<Json> out;
    if (!rows.is_array()) return out;
    for (const auto& c : rows.items()) {
        std::string cid = c.is_object() ? st_text(c.get("id")) : "";
        if (cid.empty() || cid == "*") continue;
        Json r = Json::object();
        r.set("category_id", cid);
        r.set("category_name", py_strip(py_str(or_(or_(c.get("title"), c.get("name")), Json(cid)))));
        r.set("parent_id", 0);
        out.push_back(r);
    }
    return out;
}
inline Json cat_ids(const std::string& cat) {
    Json a = Json::array();
    if (py_isdigit_str(cat)) a.push(digits_json(cat));
    return a;
}
inline std::vector<Json> st_live_rows(const PortalRoot& pr, const Json& data) {
    std::vector<Json> out;
    if (!data.is_array()) return out;
    for (const auto& ch : data.items()) {
        Json sid = ch.is_object() ? st_id(ch.get("id")) : Json();
        if (sid.is_null()) continue;
        std::string cmd = py_str(or_(ch.get("cmd"), Json("")));
        Json cmds = ch.get("cmds");
        if (cmd.empty() && cmds.is_array() && cmds.size() > 0 && cmds.at(0).is_object())
            cmd = py_str(or_(cmds.at(0).get("url"), Json("")));
        std::string cat = st_text(ch.get("tv_genre_id"));
        long long days = archive_days(ch);
        long long num = st_int(ch.get("number"));
        Json r = Json::object();
        r.set("num", static_cast<int64_t>(num ? num : static_cast<long long>(out.size()) + 1));
        std::string nm = py_strip(py_str(or_(ch.get("name"), Json(""))));
        r.set("name", nm.empty() ? "?" : nm);
        r.set("stream_type", "live");
        r.set("stream_id", sid);
        r.set("stream_icon", pr.logo(ch.get("logo")));
        r.set("epg_channel_id", py_str(or_(ch.get("xmltv_id"), Json(""))));
        r.set("added", "0");
        r.set("is_adult", st_flag(ch.get("censored")) ? 1 : 0);
        r.set("category_id", cat);
        r.set("category_ids", cat_ids(cat));
        r.set("custom_sid", "");
        r.set("direct_source", "");
        r.set("tv_archive", days ? 1 : 0);
        r.set("tv_archive_duration", static_cast<int64_t>(days));
        r.set("_cmd", cmd);
        out.push_back(r);
    }
    return out;
}
inline double py_round1(double x) {  // round(x, 1): correctly rounded, ties to even on the exact binary value
    char b[64];
    std::snprintf(b, sizeof b, "%.1f", x);
    return std::strtod(b, nullptr);
}
inline std::vector<Json> st_title_rows(const PortalRoot& pr, const std::string& module, const std::string& category,
                                       const std::vector<Json>& data) {
    std::vector<Json> out;
    for (const auto& v : data) {
        if (!v.is_object()) throw std::runtime_error("AttributeError");
        Json vid = st_id(v.get("id"));
        if (vid.is_null()) continue;
        std::string cat = st_text(v.get("category_id"));
        if (cat.empty()) cat = category == "*" ? "" : category;
        std::string rating = st_rating(v);
        std::string image = pr.image(or_(or_(v.get("screenshot_uri"), v.get("cover")), v.get("poster")));
        auto ad = utc_stamp(v.get("added"));
        std::string added = std::to_string(ad ? *ad : 0);
        std::string cmd = py_str(or_(v.get("cmd"), Json("")));
        long long secs = st_int(v.get("time")) * 60;
        std::string year = py_strip(py_str(or_(v.get("year"), Json(""))));
        Json row = Json::object();
        row.set("num", static_cast<int64_t>(out.size() + 1));
        std::string nm = py_strip(py_str(or_(or_(v.get("name"), v.get("o_name")), Json(""))));
        row.set("name", nm.empty() ? "?" : nm);
        row.set("rating", rating);
        row.set("rating_5based", py_round1(st_float(Json(rating)) / 2));
        row.set("category_id", cat);
        row.set("category_ids", cat_ids(cat));
        std::string plot = py_strip(py_str(or_(v.get("description"), Json("")))),
                    cast = py_strip(py_str(or_(v.get("actors"), Json("")))),
                    dir = py_strip(py_str(or_(v.get("director"), Json("")))),
                    genre = py_strip(py_str(or_(v.get("genres_str"), Json(""))));
        if (module == "series" || st_flag(v.get("is_series"))) {
            row.set("plot", plot);
            row.set("cast", cast);
            row.set("director", dir);
            row.set("genre", genre);
            row.set("series_id", vid);
            row.set("cover", image);
            row.set("releaseDate", year);
            row.set("last_modified", added);
            row.set("backdrop_path", Json::array());
            row.set("youtube_trailer", "");
            long long mins = secs / 60;  // secs is a multiple of 60: floor division is exact
            row.set("episode_run_time", mins ? std::to_string(mins) : "");
            row.set("_cmd", cmd);
            row.set("_series", numbers_json(st_numbers(v.get("series"))));
        } else {
            Json d = Json::object();
            d.set("plot", plot);
            d.set("cast", cast);
            d.set("director", dir);
            d.set("genre", genre);
            d.set("o_name", py_strip(py_str(or_(v.get("o_name"), Json("")))));
            d.set("description", plot);
            d.set("actors", cast);
            d.set("releasedate", year);
            d.set("duration", st_hms(secs));
            d.set("duration_secs", static_cast<int64_t>(secs));
            d.set("country", py_strip(py_str(or_(v.get("country"), Json("")))));
            d.set("age", py_strip(py_str(or_(v.get("age"), Json("")))));
            row.set("stream_type", "movie");
            row.set("stream_id", vid);
            row.set("stream_icon", image);
            row.set("added", added);
            row.set("is_adult", st_flag(v.get("censored")) ? 1 : 0);
            row.set("container_extension", st_container(Json(cmd)));
            row.set("custom_sid", "");
            row.set("direct_source", "");
            row.set("_cmd", cmd);
            row.set("_info", d);
        }
        out.push_back(row);
    }
    return out;
}
// A portal's programmes as Xtream's epg_listings (title and description base64, times as unix stamps).
inline std::vector<Json> st_programmes(const Json& rows, const std::string& channel) {
    std::map<long long, Json> by_start;
    if (rows.is_array())
        for (const auto& p : rows.items()) {
            if (!p.is_object()) continue;
            long long start = st_int(p.get("start_timestamp"));
            if (!start) {
                auto u = utc_stamp(p.get("time"));
                start = u ? *u : 0;
            }
            if (start <= 0) continue;
            long long stop = st_int(p.get("stop_timestamp"));
            if (!stop) {
                auto u = utc_stamp(p.get("time_to"));
                stop = u ? *u : start + st_int(p.get("duration"));
            }
            std::string pid = py_str(or_(p.get("id"), Json("")));
            if (by_start.count(start)) continue;
            Json r = Json::object();
            r.set("id", pid);
            r.set("epg_id", pid);
            r.set("title", b64_encode(py_strip(py_str(or_(p.get("name"), Json(""))))));
            r.set("lang", "");
            r.set("start", st_local(start));
            r.set("end", st_local(stop));
            r.set("description", b64_encode(py_strip(py_str(or_(p.get("descr"), Json(""))))));
            r.set("channel_id", channel);
            r.set("start_timestamp", std::to_string(start));
            r.set("stop_timestamp", std::to_string(stop));
            by_start.emplace(start, r);
        }
    std::vector<Json> out;
    for (auto& kv : by_start) out.push_back(kv.second);
    return out;
}

// ---- series: seasons and episodes ------------------------------------------------------------------------------------------
struct StEpisode {
    std::string eid;
    long long n;
    Json erow, rec;
};
struct StSeason {
    long long snum;
    std::string name;
    std::vector<StEpisode> eps;
};
using DrillFn = std::function<std::vector<Json>(const std::string& season_id)>;
inline std::string first_digits(const std::string& name) {
    auto cps = to_cps(name);
    auto isd = [](char32_t c) {
        if (c < 0x80) return c >= '0' && c <= '9';
        std::string f = fold_digits(from_cps({c}));
        return f.size() == 1 && f[0] >= '0' && f[0] <= '9';
    };
    for (size_t i = 0; i < cps.size(); i++)
        if (isd(cps[i])) {
            size_t j = i;
            while (j < cps.size() && isd(cps[j])) j++;
            return from_cps(cps, i, j);
        }
    return "";
}
inline StSeason st_season(const std::string& module, const std::string& sid, long long index, const Json& srow,
                          const DrillFn& drill) {
    std::string name = py_strip(py_str(or_(or_(srow.get("name"), srow.get("season_name")), Json(""))));
    std::string digits = first_digits(name);
    long long snum = st_int(srow.get("season_number"));
    if (!snum) snum = digits.empty() ? 0 : sat_int(digits);
    if (!snum) snum = index;
    auto nums = st_numbers(srow.get("series"));
    StSeason out{snum, name, {}};
    if (!nums.empty()) {
        std::string cmd = py_str(or_(srow.get("cmd"), Json("")));
        for (auto n : nums) {
            Json rec = Json::object();
            rec.set("cmd", cmd);
            rec.set("series", static_cast<int64_t>(n));
            out.eps.push_back({episode_key(sid, snum, n), n, Json::object(), rec});
        }
        return out;
    }
    std::string season_id = py_str(or_(srow.get("id"), Json("")));
    long long j = 0;
    for (const auto& erow : drill(season_id)) {
        if (!is_episode(erow)) continue;
        j++;
        long long n = st_int(erow.get("series_number"));
        if (!n) n = st_int(erow.get("episode_number"));
        if (!n) n = j;
        std::string raw_id = py_str(or_(erow.get("id"), Json("")));
        std::string eid = py_isdigit_str(raw_id) ? raw_id : episode_key(sid, snum, n);
        std::string cmd = py_str(or_(erow.get("cmd"), Json("")));
        Json rec = Json::object();
        if (!cmd.empty())
            rec.set("cmd", cmd);
        else {
            rec.set("module", module);
            rec.set("movie_id", sid);
            rec.set("season_id", season_id);
            rec.set("episode_id", raw_id);
        }
        out.eps.push_back({eid, n, erow, rec});
    }
    return out;
}
inline Json st_episode(const PortalRoot& pr, const std::string& eid, long long season, long long num, const Json& row,
                       const Json& show) {
    std::string title = py_strip(py_str(or_(row.get("name"), Json(""))));
    long long secs = st_int(row.get("time")) * 60;
    Json info = Json::object();
    info.set("movie_image", pr.image(row.get("screenshot_uri")));
    info.set("plot", py_strip(py_str(or_(row.get("description"), Json("")))));
    info.set("duration_secs", static_cast<int64_t>(secs));
    info.set("duration", st_hms(secs));
    info.set("name", title);
    Json r = Json::object();
    r.set("id", eid);
    r.set("episode_num", static_cast<int64_t>(num));
    r.set("title", title);
    r.set("container_extension", st_container(Json(py_str(or_(or_(row.get("cmd"), show.get("_cmd")), Json(""))))));
    r.set("info", info);
    r.set("custom_sid", "");
    auto ad = utc_stamp(row.get("added"));
    r.set("added", std::to_string(ad ? *ad : 0));
    r.set("season", static_cast<int64_t>(season));
    r.set("direct_source", "");
    return r;
}
// series_info's answer; *known* gets what plays each episode ("e<id>" -> how)
inline Json st_series_info(const PortalRoot& pr, const std::string& module, const std::string& sid, const Json& show_in,
                           const DrillFn& drill, Json& known) {
    Json show = show_in.is_object() ? show_in : Json::object();
    std::vector<StSeason> seasons;
    auto nums = st_numbers(show.get("_series"));
    if (!nums.empty()) {
        std::string cmd = py_str(or_(show.get("_cmd"), Json("")));
        StSeason s{1, "", {}};
        for (auto n : nums) {
            Json rec = Json::object();
            rec.set("cmd", cmd);
            rec.set("series", static_cast<int64_t>(n));
            s.eps.push_back({episode_key(sid, 1, n), n, Json::object(), rec});
        }
        seasons.push_back(s);
    } else {
        long long i = 0;
        for (const auto& r : drill("0"))
            if (is_season(r, sid)) seasons.push_back(st_season(module, sid, ++i, r, drill));
    }
    std::vector<std::pair<std::string, std::vector<Json>>> episodes;
    Json out_seasons = Json::array();
    known = Json::object();
    for (auto& s : seasons) {
        if (s.eps.empty()) continue;
        std::string key = std::to_string(s.snum);
        auto it = std::find_if(episodes.begin(), episodes.end(), [&](auto& e) { return e.first == key; });
        if (it == episodes.end()) {
            episodes.push_back({key, {}});
            it = episodes.end() - 1;
        }
        for (auto& e : s.eps) {
            it->second.push_back(st_episode(pr, e.eid, s.snum, e.n, e.erow, show));
            known.set("e" + e.eid, e.rec);
        }
        Json o = Json::object();
        o.set("season_number", static_cast<int64_t>(s.snum));
        o.set("name", s.name);
        o.set("episode_count", static_cast<int64_t>(it->second.size()));
        o.set("id", static_cast<int64_t>(s.snum));
        o.set("cover", "");
        o.set("cover_big", "");
        o.set("overview", "");
        o.set("air_date", "");
        out_seasons.push(o);
    }
    Json info = Json::object();
    for (const char* k : {"name", "cover", "plot", "cast", "director", "genre", "releaseDate", "last_modified", "rating",
                          "rating_5based", "backdrop_path", "youtube_trailer", "episode_run_time", "category_id"})
        if (show.has(k)) info.set(k, show.get(k));
    Json eps = Json::object();
    for (auto& e : episodes) {
        Json a = Json::array();
        for (auto& x : e.second) a.push(x);
        eps.set(e.first, a);
    }
    Json r = Json::object();
    r.set("seasons", out_seasons);
    r.set("info", info);
    r.set("episodes", eps);
    return r;
}

}  // namespace arm
