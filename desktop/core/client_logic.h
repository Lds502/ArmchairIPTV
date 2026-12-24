// The parts of the provider client that need no network (dopeiptv/providers/client.py): the addresses it builds,
// the M3U reader with its catch-up templates, recognising a pasted link, and the guide text helpers.
// Fetching (HTTP, the disk copy of each list) is done by the Qt layer, which hands the text to these.
#pragma once
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "json_value.h"

namespace arm {

// ---- small text helpers ------------------------------------------------------------------------------------------
inline std::string rstrip_slash(std::string s) {
    while (!s.empty() && s.back() == '/') s.pop_back();
    return s;
}
inline std::string lstrip_slash(std::string s) {
    size_t i = 0;
    while (i < s.size() && s[i] == '/') i++;
    return s.substr(i);
}
inline bool starts_with(std::string_view s, std::string_view p) {
    return s.substr(0, p.size()) == p;
}
inline bool ends_with(std::string_view s, std::string_view p) {
    return s.size() >= p.size() && s.substr(s.size() - p.size()) == p;
}
inline std::string lower_ascii(std::string s) {
    for (auto& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    return s;
}
inline std::string strip_ws(const std::string& s) {  // Python's str.strip() for the ASCII whitespace that turns up
    size_t a = 0, b = s.size();
    auto ws = [](char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v'; };
    while (a < b && ws(s[a])) a++;
    while (b > a && ws(s[b - 1])) b--;
    return s.substr(a, b - a);
}
inline bool all_digits(const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; });
}
inline std::string replace_all(std::string s, const std::string& from, const std::string& to) {
    if (from.empty()) return s;
    size_t p = 0;
    while ((p = s.find(from, p)) != std::string::npos) {
        s.replace(p, from.size(), to);
        p += to.size();
    }
    return s;
}
inline std::string fmt_time(std::time_t t, const char* f, bool utc) {
    std::tm tm{};
    if (utc)
        gmtime_r(&t, &tm);
    else
        localtime_r(&t, &tm);
    char b[64];
    std::strftime(b, sizeof b, f, &tm);
    return b;
}

// ---- addresses an Xtream provider is asked for ------------------------------------------------------------------
struct XtreamAddress {
    std::string server, username, password;

    // The server as typed, tidied: no trailing slash, and http:// when there is no scheme.
    static std::string clean_server(std::string s) {
        s = rstrip_slash(std::move(s));
        if (!starts_with(s, "http://") && !starts_with(s, "https://")) s = "http://" + s;
        return s;
    }
    XtreamAddress(const std::string& srv, std::string u, std::string p)
        : server(clean_server(srv)), username(std::move(u)), password(std::move(p)) {}

    std::string live_url(const std::string& id, const std::string& fmt = "ts") const {
        return server + "/live/" + username + "/" + password + "/" + id + "." + (fmt == "m3u8" ? "m3u8" : "ts");
    }
    std::string vod_url(const std::string& id, const std::string& ext = "") const {
        return server + "/movie/" + username + "/" + password + "/" + id + "." + (ext.empty() ? "mp4" : ext);
    }
    std::string episode_url(const std::string& id, const std::string& ext = "") const {
        return server + "/series/" + username + "/" + password + "/" + id + "." + (ext.empty() ? "mp4" : ext);
    }
    // Catch-up addresses in the order to try them. start is a Unix time; the local and UTC stamps are both offered.
    std::vector<std::string> timeshift_urls(const std::string& stream_id, std::time_t start, int duration_min) const {
        std::string dur = std::to_string(duration_min);
        std::string stamp = fmt_time(start, "%Y-%m-%d:%H-%M", false);
        std::string stamp_utc = fmt_time(start, "%Y-%m-%d:%H-%M", true);
        std::string base = server + "/timeshift/" + username + "/" + password;
        auto php = [&](const std::string& s) {
            return server + "/streaming/timeshift.php?username=" + username + "&password=" + password + "&stream=" + stream_id +
                   "&start=" + s + "&duration=" + dur;
        };
        std::vector<std::string> out = {base + "/" + dur + "/" + stamp + "/" + stream_id + ".ts",
                                        base + "/" + dur + "/" + stamp + "/" + stream_id + ".m3u8"};
        if (stamp_utc != stamp) {
            out.push_back(base + "/" + dur + "/" + stamp_utc + "/" + stream_id + ".ts");
            out.push_back(base + "/" + dur + "/" + stamp_utc + "/" + stream_id + ".m3u8");
        }
        out.push_back(php(stamp));
        if (stamp_utc != stamp) out.push_back(php(stamp_utc));
        return out;
    }
};

// ---- an M3U playlist --------------------------------------------------------------------------------------------
class M3UPlaylist {
public:
    std::string epg_url;         // the guide the playlist's #EXTM3U line points to
    std::vector<Json> channels;  // rows in the shape the Xtream list gives, plus _url

    // Replaces the channels with those in the text. False (and nothing changed) when it holds none.
    bool parse(const std::string& text) {
        std::vector<Json> out;
        std::string epg = epg_url;
        std::optional<Json> pending;
        int sid = 0;
        size_t pos = 0;
        while (pos <= text.size()) {
            size_t nl = text.find('\n', pos);
            std::string raw = text.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
            pos = nl == std::string::npos ? text.size() + 1 : nl + 1;
            // splitlines() also breaks on a lone \r; a trailing \r belongs to a \r\n pair
            if (!raw.empty() && raw.back() == '\r') raw.pop_back();
            std::string line = strip_ws(raw);
            if (line.empty()) continue;
            if (starts_with(line, "#EXTINF")) {
                std::string attrs_text, name;
                if (!match_extinf(line, attrs_text, name)) {
                    pending.reset();
                    continue;
                }
                auto attrs = find_attrs(attrs_text);
                std::string nm = strip_ws(name);
                if (nm.empty()) nm = get(attrs, "tvg-name");
                nm = strip_ws(nm);
                if (nm.empty()) nm = "?";
                std::string catchup =
                    strip_ws(!get(attrs, "catchup").empty() ? get(attrs, "catchup") : get(attrs, "catchup-type"));
                std::string src = strip_ws(get(attrs, "catchup-source"));
                std::string days = strip_ws(!get(attrs, "catchup-days").empty() ? get(attrs, "catchup-days")
                                            : !get(attrs, "timeshift").empty()  ? get(attrs, "timeshift")
                                                                                : get(attrs, "tvg-rec"));
                bool has_archive = !catchup.empty() || !src.empty() || !days.empty();
                Json p = Json::object();
                p.set("name", nm);
                p.set("stream_icon", get(attrs, "tvg-logo"));
                p.set("epg_channel_id", get(attrs, "tvg-id"));
                std::string cat = strip_ws(get(attrs, "group-title"));
                p.set("category_name", cat.empty() ? "Uncategorized" : cat);
                p.set("catchup", catchup);
                p.set("catchup_source", src);
                p.set("tv_archive", has_archive ? 1 : 0);
                p.set("tv_archive_duration",
                      all_digits(days) ? Json(static_cast<int64_t>(std::atoll(days.c_str()))) : Json(has_archive ? 7 : 0));
                std::string cid = strip_ws(get(attrs, "catchup-id"));
                if (!cid.empty()) p.set("catchup_id", cid);
                pending = p;
            } else if (starts_with(line, "#EXTM3U")) {
                auto hdr = find_attrs(line);
                std::string url = strip_ws(!get(hdr, "url-tvg").empty() ? get(hdr, "url-tvg") : get(hdr, "x-tvg-url"));
                if (!url.empty()) {
                    size_t c = url.find(',');
                    epg = strip_ws(url.substr(0, c));
                }
            } else if (line[0] == '#') {
                continue;
            } else if (pending) {
                sid++;
                pending->set("stream_id", sid);
                pending->set("num", sid);
                pending->set("category_id", pending->get("category_name"));
                pending->set("_url", line);
                out.push_back(*pending);
                pending.reset();
            }
        }
        epg_url = epg;
        if (out.empty()) return false;
        channels = std::move(out);
        return true;
    }

    // Category names in the order they first appear, as the rows Xtream gives.
    std::vector<Json> live_categories() const {
        std::vector<std::string> seen;
        std::vector<Json> out;
        for (const auto& c : channels) {
            std::string id = c.get_string("category_id");
            if (std::find(seen.begin(), seen.end(), id) != seen.end()) continue;
            seen.push_back(id);
            Json r = Json::object();
            r.set("category_id", id);
            r.set("category_name", id);
            out.push_back(r);
        }
        return out;
    }
    std::vector<Json> live_streams(const std::optional<std::string>& category_id = std::nullopt) const {
        std::vector<Json> out;
        for (const auto& c : channels)
            if (!category_id || c.get_string("category_id") == *category_id) out.push_back(c);
        return out;
    }
    const Json* channel(const std::string& stream_id) const {
        if (!all_digits(stream_id) &&
            !(stream_id.size() > 1 && (stream_id[0] == '-' || stream_id[0] == '+') && all_digits(stream_id.substr(1))))
            return nullptr;
        long long sid = std::atoll(stream_id.c_str());
        for (const auto& c : channels)
            if (c.get("stream_id").is_int() && c.get("stream_id").integer() == sid) return &c;
        return nullptr;
    }
    std::string live_url(const std::string& stream_id) const {
        const Json* c = channel(stream_id);
        return c ? c->get_string("_url") : "";
    }

    // Catch-up addresses built from the channel's catchup tags (explicit template, append, shift, flussonic).
    // `now` is a parameter so the result can be checked.
    std::vector<std::string> timeshift_urls(const std::string& stream_id, std::time_t start, int duration_min,
                                            std::time_t now) const {
        const Json* ch = channel(stream_id);
        if (!ch) return {};
        std::string base = ch->get_string("_url");
        if (base.empty()) return {};
        long long dur = static_cast<long long>(duration_min) * 60;
        long long end = start + dur;
        long long offset = std::max(0LL, static_cast<long long>(now) - static_cast<long long>(start));
        std::string src = ch->get_string("catchup_source");
        auto n = [](long long v) { return std::to_string(v); };
        std::vector<std::pair<std::string, std::string>> rep = {{"${start}", n(start)},
                                                                {"${end}", n(end)},
                                                                {"${timestamp}", n(start)},
                                                                {"${utc}", n(start)},
                                                                {"${lutc}", n(now)},
                                                                {"${now}", n(now)},
                                                                {"${duration}", n(dur)},
                                                                {"${offset}", n(offset)},
                                                                {"{utc}", n(start)},
                                                                {"{utcend}", n(end)},
                                                                {"{start}", n(start)},
                                                                {"{end}", n(end)},
                                                                {"{duration}", n(dur)},
                                                                {"{offset}", n(offset)},
                                                                {"{lutc}", n(now)},
                                                                {"{Y}", fmt_time(start, "%Y", false)},
                                                                {"{m}", fmt_time(start, "%m", false)},
                                                                {"{d}", fmt_time(start, "%d", false)},
                                                                {"{H}", fmt_time(start, "%H", false)},
                                                                {"{M}", fmt_time(start, "%M", false)},
                                                                {"{S}", fmt_time(start, "%S", false)}};
        auto subst = [&](std::string t) {
            for (const auto& kv : rep) t = replace_all(t, kv.first, kv.second);
            return t;
        };
        std::vector<std::string> cands;
        if (!src.empty()) {
            std::string s = subst(src);
            if (starts_with(s, "?") || starts_with(s, "&"))
                cands.push_back(base.substr(0, base.find('?')) + s);
            else if (s.find("://") != std::string::npos)
                cands.push_back(s);
            else
                cands.push_back(rstrip_slash(base) + "/" + lstrip_slash(s));
        }
        cands.push_back(base + (base.find('?') != std::string::npos ? "&" : "?") + "utc=" + n(start) + "&lutc=" + n(now));
        // flussonic path forms: (.*/)[^/]+\.(m3u8|ts)(\?.*)?$
        size_t q = base.find('?');
        std::string path = q == std::string::npos ? base : base.substr(0, q);
        std::string qs = q == std::string::npos ? "" : base.substr(q);
        size_t slash = path.rfind('/');
        if (slash != std::string::npos && slash + 1 < path.size()) {
            std::string file = path.substr(slash + 1);
            size_t dot = file.rfind('.');
            if (dot != std::string::npos && dot > 0) {
                std::string ext = file.substr(dot + 1);
                if ((ext == "m3u8" || ext == "ts") && file.find('/') == std::string::npos) {
                    std::string pre = path.substr(0, slash + 1);
                    cands.push_back(pre + "timeshift_abs-" + n(start) + "." + ext + qs);
                    cands.push_back(pre + "index-" + n(start) + "-" + n(dur) + "." + ext + qs);
                }
            }
        }
        std::vector<std::string> out;
        for (const auto& u : cands)
            if (!u.empty() && std::find(out.begin(), out.end(), u) == out.end()) out.push_back(u);
        return out;
    }

private:
    using Attrs = std::vector<std::pair<std::string, std::string>>;
    static std::string get(const Attrs& a, const std::string& k) {
        for (auto it = a.rbegin(); it != a.rend(); ++it)
            if (it->first == k) return it->second;  // a later one wins, as dict() does
        return "";
    }
    static bool word_char(char c) {
        return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || static_cast<unsigned char>(c) >= 0x80;
    }
    // ([\w-]+)="([^"]*)"  found anywhere in the text, left to right without overlap
    static Attrs find_attrs(const std::string& s) {
        Attrs out;
        size_t i = 0;
        while (i < s.size()) {
            size_t j = i;
            while (j < s.size() && (word_char(s[j]) || s[j] == '-')) j++;
            if (j > i && j + 1 < s.size() && s[j] == '=' && s[j + 1] == '"') {
                size_t q = s.find('"', j + 2);
                if (q != std::string::npos) {
                    out.emplace_back(s.substr(i, j - i), s.substr(j + 2, q - j - 2));
                    i = q + 1;
                    continue;
                }
            }
            i = (j > i) ? i + 1 : i + 1;  // a name that did not match: try again one character on
        }
        return out;
    }
    // #EXTINF:\s*-?[\d.]*(?P<attrs>(?:[^,"]|"[^"]*")*),(?P<name>.*)  then the looser
    // #EXTINF:-?\d*\s*(?P<attrs>[^,]*),(?P<name>.*)
    static bool match_extinf(const std::string& line, std::string& attrs, std::string& name) {
        const size_t h = 8;  // "#EXTINF:"
        if (line.size() < h) return false;
        {
            size_t i = h;
            while (i < line.size() && std::isspace(static_cast<unsigned char>(line[i]))) i++;
            if (i < line.size() && line[i] == '-') i++;
            while (i < line.size() && (std::isdigit(static_cast<unsigned char>(line[i])) || line[i] == '.')) i++;
            size_t a0 = i;
            for (;;) {
                if (i >= line.size()) break;
                if (line[i] == '"') {
                    size_t q = line.find('"', i + 1);
                    if (q == std::string::npos) break;
                    i = q + 1;
                } else if (line[i] == ',')
                    break;
                else
                    i++;
            }
            if (i < line.size() && line[i] == ',') {
                attrs = line.substr(a0, i - a0);
                name = line.substr(i + 1);
                return true;
            }
        }
        size_t i = h;
        if (i < line.size() && line[i] == '-') i++;
        while (i < line.size() && std::isdigit(static_cast<unsigned char>(line[i]))) i++;
        while (i < line.size() && std::isspace(static_cast<unsigned char>(line[i]))) i++;
        size_t c = line.find(',', i);
        if (c == std::string::npos) return false;
        attrs = line.substr(i, c - i);
        name = line.substr(c + 1);
        return true;
    }
};

// ---- pasted links -----------------------------------------------------------------------------------------------
struct UrlParts {
    std::string scheme, netloc, path, query;
};

// A forgiving urlparse: scheme://netloc/path?query#fragment.
inline UrlParts url_split(const std::string& u) {
    UrlParts p;
    size_t sch = u.find("://");
    size_t start = 0;
    if (sch != std::string::npos) {
        bool ok = sch > 0 && std::isalpha(static_cast<unsigned char>(u[0]));
        for (size_t i = 0; i < sch && ok; i++)
            if (!(std::isalnum(static_cast<unsigned char>(u[i])) || u[i] == '+' || u[i] == '-' || u[i] == '.')) ok = false;
        if (ok) {
            p.scheme = lower_ascii(u.substr(0, sch));
            start = sch + 3;
        }
    }
    std::string rest = u.substr(start);
    size_t frag = rest.find('#');
    if (frag != std::string::npos) rest = rest.substr(0, frag);
    if (start > 0) {
        size_t e = rest.find_first_of("/?");
        p.netloc = rest.substr(0, e);
        rest = e == std::string::npos ? "" : rest.substr(e);
    }
    size_t q = rest.find('?');
    p.path = rest.substr(0, q);
    if (q != std::string::npos) p.query = rest.substr(q + 1);
    return p;
}
inline std::string url_unquote_plus(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '+')
            out += ' ';
        else if (s[i] == '%' && i + 2 < s.size() + 0 && std::isxdigit(static_cast<unsigned char>(s[i + 1])) &&
                 std::isxdigit(static_cast<unsigned char>(s[i + 2]))) {
            out += static_cast<char>(std::stoi(s.substr(i + 1, 2), nullptr, 16));
            i += 2;
        } else
            out += s[i];
    }
    return out;
}
// The first non-blank value of a query key, or "".
inline std::string query_value(const std::string& query, const std::string& key) {
    size_t i = 0;
    while (i <= query.size()) {
        size_t amp = query.find('&', i);
        std::string pair = query.substr(i, amp == std::string::npos ? std::string::npos : amp - i);
        size_t eq = pair.find('=');
        if (eq != std::string::npos && url_unquote_plus(pair.substr(0, eq)) == key) {
            std::string v = url_unquote_plus(pair.substr(eq + 1));
            if (!v.empty()) return v;
        }
        if (amp == std::string::npos) break;
        i = amp + 1;
    }
    return "";
}
inline bool ci_ends_with(const std::string& s, const std::string& suffix) {
    return ends_with(lower_ascii(s), suffix);
}

struct XtreamLink {
    std::string server, username, password;
};
// (server, user, password) from a pasted Xtream link, or nullopt.
inline std::optional<XtreamLink> parse_xtream_url(const std::string& text) {
    std::string s = strip_ws(text);
    if (s.empty() || s.find("://") == std::string::npos) return std::nullopt;
    UrlParts u = url_split(s);
    if (u.scheme.empty() || u.netloc.empty()) return std::nullopt;
    std::string server = u.scheme + "://" + u.netloc;
    std::string user = strip_ws(query_value(u.query, "username")), pw = strip_ws(query_value(u.query, "password"));
    if (!user.empty() && !pw.empty()) return XtreamLink{server, user, pw};
    if (ci_ends_with(u.path, ".m3u") || ci_ends_with(u.path, ".m3u8")) return std::nullopt;
    std::vector<std::string> parts;
    size_t i = 0;
    while (i <= u.path.size()) {
        size_t sl = u.path.find('/', i);
        std::string seg = u.path.substr(i, sl == std::string::npos ? std::string::npos : sl - i);
        if (!seg.empty()) parts.push_back(seg);
        if (sl == std::string::npos) break;
        i = sl + 1;
    }
    if (!parts.empty() && (parts[0] == "live" || parts[0] == "movie" || parts[0] == "series" || parts[0] == "timeshift"))
        parts.erase(parts.begin());
    if (parts.size() >= 3 && !parts[0].empty() && !parts[1].empty()) {
        // the last part must be \d+(\.[A-Za-z0-9]{1,5})?
        const std::string& last = parts.back();
        size_t d = 0;
        while (d < last.size() && std::isdigit(static_cast<unsigned char>(last[d]))) d++;
        bool ok = d > 0;
        if (ok && d < last.size()) {
            ok = last[d] == '.' && last.size() - d - 1 >= 1 && last.size() - d - 1 <= 5;
            for (size_t k = d + 1; ok && k < last.size(); k++)
                if (!std::isalnum(static_cast<unsigned char>(last[k])) || static_cast<unsigned char>(last[k]) >= 0x80) ok = false;
        }
        if (ok) return XtreamLink{server, parts[0], parts[1]};
    }
    return std::nullopt;
}

struct ProviderLink {
    std::string kind, server, username, password;
};

inline std::optional<ProviderLink> detect_link_once(const std::string& s) {
    if (auto p = parse_xtream_url(s)) return ProviderLink{"xtream", p->server, p->username, p->password};
    UrlParts u = url_split(s);
    if (!u.scheme.empty() && !u.netloc.empty() &&
        (ci_ends_with(u.path, ".m3u") || ci_ends_with(u.path, ".m3u8") ||
         lower_ascii(u.query).find("type=m3u") != std::string::npos))
        return ProviderLink{"m3u", s, "", ""};
    return std::nullopt;
}
inline bool sane_link_netloc(const std::string& url) {
    std::string n = lower_ascii(url_split(url).netloc);
    return !n.empty() && n.find("http:") == std::string::npos && n.find("https:") == std::string::npos;
}
// Classifies a pasted link: xtream (with credentials), m3u (a plain playlist) or nothing.
inline std::optional<ProviderLink> detect_provider_link(const std::string& text) {
    std::string s = strip_ws(text);
    if (s.find("://") == std::string::npos) return std::nullopt;
    auto got = detect_link_once(s);
    if (got && sane_link_netloc(got->server)) return got;
    size_t last = std::string::npos;  // the last http(s):// in the text, in any case
    std::string low = lower_ascii(s);
    for (size_t p = low.find("http"); p != std::string::npos; p = low.find("http", p + 1))
        if (starts_with(std::string_view(low).substr(p), "http://") || starts_with(std::string_view(low).substr(p), "https://"))
            last = p;
    if (last != std::string::npos && last > 0) {
        got = detect_link_once(s.substr(last));
        if (got && sane_link_netloc(got->server)) return got;
    }
    return std::nullopt;
}
// What a drop on the window adds: a local .m3u/.m3u8 file, or a link classified like a pasted one.
inline std::optional<ProviderLink> dropped_playlist(const std::vector<std::string>& sources) {
    for (const auto& src : sources) {
        std::string s = strip_ws(src);
        if (s.empty()) continue;
        if (s.find("://") == std::string::npos) {
            if (ci_ends_with(s, ".m3u") || ci_ends_with(s, ".m3u8")) return ProviderLink{"m3u", s, "", ""};
            continue;
        }
        std::string low = lower_ascii(s);
        if (starts_with(low, "http://") || starts_with(low, "https://")) {
            if (auto f = detect_provider_link(s)) return f;
        }
    }
    return std::nullopt;
}

// ---- guide text from the provider ---------------------------------------------------------------------------------
// Python's html.unescape for the text a provider's guide carries. Numeric references are handled in full; the named ones
// are the common set (a name not listed is left as written).
inline void put_utf8(std::string& o, unsigned cp) {
    if (cp < 0x80)
        o += static_cast<char>(cp);
    else if (cp < 0x800) {
        o += static_cast<char>(0xC0 | (cp >> 6));
        o += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        o += static_cast<char>(0xE0 | (cp >> 12));
        o += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        o += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        o += static_cast<char>(0xF0 | (cp >> 18));
        o += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        o += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        o += static_cast<char>(0x80 | (cp & 0x3F));
    }
}
inline std::string html_unescape(const std::string& s) {
    struct Ent {
        const char* name;
        const char* text;
        bool legacy;
    };  // legacy: also valid without the closing ';'
    static const Ent table[] = {{"amp", "&", true},
                                {"AMP", "&", true},
                                {"lt", "<", true},
                                {"LT", "<", true},
                                {"gt", ">", true},
                                {"GT", ">", true},
                                {"quot", "\"", true},
                                {"QUOT", "\"", true},
                                {"apos", "'", false},
                                {"nbsp", "\xC2\xA0", true},
                                {"copy", "\xC2\xA9", true},
                                {"reg", "\xC2\xAE", true},
                                {"eacute", "\xC3\xA9", true},
                                {"egrave", "\xC3\xA8", true},
                                {"agrave", "\xC3\xA0", true},
                                {"aacute", "\xC3\xA1", true},
                                {"uuml", "\xC3\xBC", true},
                                {"ouml", "\xC3\xB6", true},
                                {"auml", "\xC3\xA4", true},
                                {"ntilde", "\xC3\xB1", true},
                                {"ccedil", "\xC3\xA7", true},
                                {"hellip", "\xE2\x80\xA6", false},
                                {"ndash", "\xE2\x80\x93", false},
                                {"mdash", "\xE2\x80\x94", false},
                                {"lsquo", "\xE2\x80\x98", false},
                                {"rsquo", "\xE2\x80\x99", false},
                                {"ldquo", "\xE2\x80\x9C", false},
                                {"rdquo", "\xE2\x80\x9D", false}};
    static const unsigned cp1252[32] = {0x20AC, 0x81,   0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
                                        0x2039, 0x0152, 0x8D,   0x017D, 0x8F,   0x90,   0x2018, 0x2019, 0x201C, 0x201D, 0x2022,
                                        0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x9D,   0x017E, 0x0178};
    auto lookup = [&](const std::string& n, bool semicolon) -> const char* {
        for (const auto& e : table)
            if (n == e.name && (semicolon || e.legacy)) return e.text;
        return nullptr;
    };
    auto is_hex = [](char c) { return std::isxdigit(static_cast<unsigned char>(c)) != 0; };
    auto is_dig = [](char c) { return c >= '0' && c <= '9'; };
    std::string out;
    size_t i = 0;
    while (i < s.size()) {
        if (s[i] != '&') {
            out += s[i++];
            continue;
        }
        size_t j = i + 1;
        if (j < s.size() && s[j] == '#') {
            size_t k = j + 1;
            bool hex = k < s.size() && (s[k] == 'x' || s[k] == 'X');
            if (hex) k++;
            size_t d0 = k;
            while (k < s.size() && (hex ? is_hex(s[k]) : is_dig(s[k]))) k++;
            if (k == d0) {
                out += s[i++];
                continue;
            }  // "&#" with no number: not a reference
            unsigned long long num = 0;
            for (size_t m = d0; m < k; m++) {
                num = num * (hex ? 16 : 10) +
                      static_cast<unsigned>(
                          hex ? (std::isdigit(static_cast<unsigned char>(s[m])) ? s[m] - '0' : std::tolower(s[m]) - 'a' + 10)
                              : s[m] - '0');
                if (num > 0x110000) num = 0x110000;  // far past the end: stays invalid
            }
            if (k < s.size() && s[k] == ';') k++;
            i = k;
            if (num == 0)
                put_utf8(out, 0xFFFD);
            else if (num == 0x0D)
                out += '\r';
            else if (num >= 0x80 && num <= 0x9F)
                put_utf8(out, cp1252[num - 0x80]);
            else if ((num >= 0xD800 && num <= 0xDFFF) || num > 0x10FFFF)
                put_utf8(out, 0xFFFD);
            else if ((num >= 0x1 && num <= 0x8) || (num >= 0xE && num <= 0x1F) || (num >= 0x7F && num <= 0x9F) ||
                     (num >= 0xFDD0 && num <= 0xFDEF) || num == 0xB || (num & 0xFFFE) == 0xFFFE) { /* dropped */
            } else
                put_utf8(out, static_cast<unsigned>(num));
            continue;
        }
        size_t k = j;
        while (k < s.size() && k - j < 32 &&
               !(s[k] == '\t' || s[k] == '\n' || s[k] == '\f' || s[k] == ' ' || s[k] == '<' || s[k] == '&' || s[k] == '#' ||
                 s[k] == ';'))
            k++;
        if (k == j) {
            out += s[i++];
            continue;
        }  // a bare '&'
        bool semi = k < s.size() && s[k] == ';';
        std::string name = s.substr(j, k - j);
        if (semi) k++;
        if (const char* t = lookup(name, semi)) {
            out += t;
            i = k;
            continue;
        }
        bool done = false;
        for (size_t x = name.size() - (semi ? 0 : 1) + 0; x >= 2 && !done; x--) {  // the longest legacy name the text starts with
            std::string pre = name.substr(0, std::min(x, name.size()));
            if (const char* t = lookup(pre, false)) {
                out += t;
                out.append(s, j + pre.size(), k - j - pre.size());
                i = k;
                done = true;
            }
        }
        if (!done) {
            out += '&';
            i = j;
        }
    }
    return out;
}
// How many bytes starting at i form a good UTF-8 character, or the good beginning of an incomplete one (0: a bad byte).
inline size_t utf8_prefix(const std::string& b, size_t i) {
    auto at = [&](size_t k) { return k < b.size() ? static_cast<unsigned char>(b[k]) : 0u; };
    auto cont = [&](size_t k, unsigned lo = 0x80, unsigned hi = 0xBF) { return k < b.size() && at(k) >= lo && at(k) <= hi; };
    unsigned c = at(i);
    if (c < 0x80) return 1;
    if (c >= 0xC2 && c <= 0xDF) return cont(i + 1) ? 2 : 1;
    if (c >= 0xE0 && c <= 0xEF) {
        unsigned lo = c == 0xE0 ? 0xA0 : 0x80, hi = c == 0xED ? 0x9F : 0xBF;
        if (!cont(i + 1, lo, hi)) return 1;
        return cont(i + 2) ? 3 : 2;
    }
    if (c >= 0xF0 && c <= 0xF4) {
        unsigned lo = c == 0xF0 ? 0x90 : 0x80, hi = c == 0xF4 ? 0x8F : 0xBF;
        if (!cont(i + 1, lo, hi)) return 1;
        if (!cont(i + 2)) return 2;
        return cont(i + 3) ? 4 : 3;
    }
    return 0;
}
inline bool utf8_complete(const std::string& b, size_t i, size_t n) {
    unsigned c = static_cast<unsigned char>(b[i]);
    size_t want = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
    return n == want;
}
// Xtream's base64 text in the guide; the text unchanged when it is not base64.
inline std::string b64_text(const std::string& text) {
    if (text.empty()) return "";
    std::string data;
    for (char c : text)
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '+' || c == '/' || c == '=') data += c;
    size_t pad = 0;
    while (!data.empty() && data.back() == '=') {
        data.pop_back();
        pad++;
    }
    if (data.empty() && pad > 0) return "";  // "====" decodes to nothing
    if (data.find('=') != std::string::npos || pad > 2 || (data.size() + pad) % 4 != 0 || data.size() % 4 == 1) return text;
    std::string bytes;
    unsigned buf = 0;
    int bits = 0;
    for (char c : data) {
        int v = (c >= 'A' && c <= 'Z')   ? c - 'A'
                : (c >= 'a' && c <= 'z') ? c - 'a' + 26
                : (c >= '0' && c <= '9') ? c - '0' + 52
                : c == '+'               ? 62
                                         : 63;
        buf = (buf << 6) | static_cast<unsigned>(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            bytes += static_cast<char>((buf >> bits) & 0xFF);
        }
    }
    // UTF-8 with each bad stretch replaced by one U+FFFD, as Python's errors="replace" does
    std::string valid;
    for (size_t i = 0; i < bytes.size();) {
        size_t n = utf8_prefix(bytes, i);  // bytes of a good character at i, or of the good start of a bad one
        if (n > 0 && utf8_complete(bytes, i, n))
            valid.append(bytes, i, n);
        else
            valid += "\xEF\xBF\xBD";
        i += n > 0 ? n : 1;
    }
    return strip_ws(html_unescape(valid));
}

// One time of a guide entry as a Unix time: the *_timestamp field first, else the "YYYY-MM-DD HH:MM[:SS]" text read as
// local time. nullopt where neither works.
inline std::optional<double> epg_time(const Json& entry, const char* ts_key, const char* str_key) {
    Json v = entry.get(ts_key);
    if (v.truthy()) {
        if (v.is_number()) return static_cast<double>(v.integer());
        if (v.is_string()) {
            std::string t = strip_ws(v.str());
            size_t i = (!t.empty() && (t[0] == '-' || t[0] == '+')) ? 1 : 0;
            if (i < t.size() && all_digits(t.substr(i))) return static_cast<double>(std::atoll(t.c_str()));
        }
    }
    Json sv = entry.get(str_key);
    if (sv.truthy() && sv.is_string()) {
        const std::string& t = sv.str();
        // %Y-%m-%d %H:%M[:%S]  (4-digit year, 1-2 digit fields, whitespace between date and time)
        size_t p = 0;
        auto num = [&](size_t lo, size_t hi, int& v) {
            size_t a = p;
            while (p < t.size() && t[p] >= '0' && t[p] <= '9' && p - a < hi) p++;
            if (p - a < lo) return false;
            v = std::atoi(t.substr(a, p - a).c_str());
            return true;
        };
        auto lit = [&](char c) {
            if (p < t.size() && t[p] == c) {
                p++;
                return true;
            }
            return false;
        };
        int Y = 0, M = 0, D = 0, h = 0, m = 0, sec = 0;
        bool ok = num(4, 4, Y) && lit('-') && num(1, 2, M) && lit('-') && num(1, 2, D);
        if (ok) {
            size_t w = p;
            while (p < t.size() && std::isspace(static_cast<unsigned char>(t[p]))) p++;
            ok = p > w && num(1, 2, h) && lit(':') && num(1, 2, m);
        }
        if (ok && p < t.size()) ok = lit(':') && num(1, 2, sec);
        static const int mdays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        if (ok)
            ok = p == t.size() && Y >= 1 && M >= 1 && M <= 12 && h <= 23 && m <= 59 && sec <= 59 && D >= 1 &&
                 D <= mdays[M - 1] + ((M == 2 && (Y % 4 == 0 && (Y % 100 != 0 || Y % 400 == 0))) ? 1 : 0);
        if (ok) {
            std::tm tm{};
            tm.tm_year = Y - 1900;
            tm.tm_mon = M - 1;
            tm.tm_mday = D;
            tm.tm_hour = h;
            tm.tm_min = m;
            tm.tm_sec = sec;
            tm.tm_isdst = -1;
            std::time_t r = std::mktime(&tm);
            if (r != static_cast<std::time_t>(-1)) return static_cast<double>(r);
        }
    }
    return std::nullopt;
}

}  // namespace arm
