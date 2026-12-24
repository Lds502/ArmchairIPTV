// The pure parts of the home-network box clients (providers/boxes.py, enigma2.py, tvheadend.py, hdhomerun.py): text cleaning,
// stable channel ids, address building, XMLTV output, and the rows each kind makes from what the box answered.
// HTTP and XML reading are the Qt layer's (QNetworkAccessManager, QXmlStreamReader); these take what was read.
#pragma once
#include <algorithm>
#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <vector>
#include "catalog_logic.h"
#include "ipaddr.h"

namespace arm {

// ---- small shared helpers ----------------------------------------------------------------------------------------------
inline uint32_t crc32_of(const std::string& s) {
    static uint32_t table[256];
    static bool init = false;
    if (!init) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        init = true;
    }
    uint32_t c = 0xFFFFFFFFu;
    for (unsigned char ch : s) c = table[(c ^ ch) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}
// urllib.parse.quote(s, safe=...) on UTF-8 bytes
inline std::string url_quote(const std::string& s, const std::string& safe = "/") {
    static const char* hex = "0123456789ABCDEF";
    std::string o;
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '_' || c == '.' || c == '-' || c == '~' ||
            safe.find(static_cast<char>(c)) != std::string::npos)
            o += static_cast<char>(c);
        else {
            o += '%';
            o += hex[c >> 4];
            o += hex[c & 15];
        }
    }
    return o;
}
// urllib.parse.unquote: %XX decoded as UTF-8, bad bytes become U+FFFD
inline std::string url_unquote(const std::string& s) {
    std::string bytes;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '%' && i + 2 < s.size() + 0 && std::isxdigit(static_cast<unsigned char>(s[i + 1])) &&
            std::isxdigit(static_cast<unsigned char>(s[i + 2]))) {
            bytes += static_cast<char>(std::stoi(s.substr(i + 1, 2), nullptr, 16));
            i += 2;
        } else
            bytes += s[i];
    }
    std::string valid;
    for (size_t i = 0; i < bytes.size();) {
        size_t n = utf8_prefix(bytes, i);
        if (n > 0 && utf8_complete(bytes, i, n))
            valid.append(bytes, i, n);
        else
            valid += "\xEF\xBF\xBD";
        i += n > 0 ? n : 1;
    }
    return valid;
}
struct Split5 {
    std::string scheme, netloc, path, query, fragment;
};
inline Split5 split5(const std::string& u) {
    Split5 r;
    std::string rest = u;
    size_t colon = rest.find(':');
    if (colon != std::string::npos && colon > 0 && std::isalpha(static_cast<unsigned char>(rest[0]))) {
        bool ok = true;
        for (size_t i = 0; i < colon; i++)
            if (!(std::isalnum(static_cast<unsigned char>(rest[i])) || rest[i] == '+' || rest[i] == '-' || rest[i] == '.'))
                ok = false;
        if (ok) {
            r.scheme = lower_ascii(rest.substr(0, colon));
            rest = rest.substr(colon + 1);
        }
    }
    if (starts_with(rest, "//")) {
        size_t e = rest.find_first_of("/?#", 2);
        r.netloc = rest.substr(2, e == std::string::npos ? std::string::npos : e - 2);
        rest = e == std::string::npos ? "" : rest.substr(e);
    }
    size_t h = rest.find('#');
    if (h != std::string::npos) {
        r.fragment = rest.substr(h + 1);
        rest = rest.substr(0, h);
    }
    size_t q = rest.find('?');
    if (q != std::string::npos) {
        r.query = rest.substr(q + 1);
        rest = rest.substr(0, q);
    }
    r.path = rest;
    return r;
}
inline std::string unsplit5(const Split5& s) {
    std::string url = s.path;
    if (!s.netloc.empty()) {  // Python 3.12 and later; older ones also add "//" for an empty host of a known scheme
        if (!url.empty() && url[0] != '/') url = "/" + url;
        url = "//" + s.netloc + url;
    } else if (starts_with(url, "//"))
        url = "//" + url;
    if (!s.scheme.empty()) url = s.scheme + ":" + url;
    if (!s.query.empty()) url += "?" + s.query;
    if (!s.fragment.empty()) url += "#" + s.fragment;
    return url;
}
// ---- urlsplit, the way Python 3.13 reads it (a bad bracket in the host raises)
// -------------------------------------------------
struct PySplit {
    std::string scheme, netloc, path, query, fragment;
};
inline std::optional<PySplit> py_urlsplit(std::string url) {
    size_t a = 0;
    while (a < url.size() && static_cast<unsigned char>(url[a]) <= 0x20) a++;
    url = url.substr(a);
    std::string t;
    for (char c : url)
        if (c != '\t' && c != '\r' && c != '\n') t += c;
    Split5 s = split5(t);
    if ((s.netloc.find('[') != std::string::npos) != (s.netloc.find(']') != std::string::npos)) return std::nullopt;
    if (s.netloc.find('[') != std::string::npos &&
        s.netloc.find(']') != std::string::npos) {  // Python 3.13's _check_bracketed_netloc
        size_t at = s.netloc.rfind('@');
        std::string hp = at == std::string::npos ? s.netloc : s.netloc.substr(at + 1), host;
        size_t ob = hp.find('[');
        if (ob != std::string::npos) {
            if (ob > 0) return std::nullopt;  // no data before the bracket
            std::string rest = hp.substr(1);
            size_t cb = rest.find(']');
            host = rest.substr(0, cb);
            std::string port = cb == std::string::npos ? "" : rest.substr(cb + 1);
            if (!port.empty() && port[0] != ':') return std::nullopt;  // none after it but a port
        } else
            host = hp.substr(0, hp.find(':'));
        if (!host.empty() && (host[0] == 'v' || host[0] == 'V')) {  // IPvFuture: v<hex>.<anything>
            size_t dot = host.find('.');
            bool ok = dot != std::string::npos && dot >= 2 && dot + 1 < host.size();
            for (size_t i = 1; ok && i < dot; i++)
                if (!std::isxdigit(static_cast<unsigned char>(host[i]))) ok = false;
            if (!ok) return std::nullopt;
        } else {
            std::string addr = host;
            size_t pct = host.find('%');
            if (pct != std::string::npos) {  // a zone: "fe80::1%eth0" (not empty, no / or second %)
                std::string zone = host.substr(pct + 1);
                addr = host.substr(0, pct);
                if (zone.empty() || zone.find('/') != std::string::npos || zone.find('%') != std::string::npos)
                    return std::nullopt;
            }
            if (!ip6_parse(addr)) return std::nullopt;  // not an address, or an IPv4 one (not allowed in brackets)
        }
    }
    return PySplit{s.scheme, s.netloc, s.path, s.query, s.fragment};
}
// .hostname: lower case, no login, no port, no brackets; "" for none
inline std::string py_hostname(const std::string& netloc) {
    size_t at = netloc.rfind('@');
    std::string h = at == std::string::npos ? netloc : netloc.substr(at + 1);
    if (h.find('[') != std::string::npos) {
        h = h.substr(h.find('[') + 1);
        h = h.substr(0, h.find(']'));
    } else
        h = h.substr(0, h.find(':'));
    return lower_ascii(h);
}

struct HostPort {
    std::string host;
    int port = -1;
    bool bad = false;
};
inline HostPort host_port(const std::string& netloc_in) {
    HostPort r;
    std::string nl = netloc_in;
    size_t at = nl.rfind('@');
    if (at != std::string::npos) nl = nl.substr(at + 1);
    std::string port;
    if (!nl.empty() && nl[0] == '[') {
        size_t rb = nl.find(']');
        if (rb == std::string::npos) {
            r.bad = true;
            return r;
        }
        r.host = nl.substr(1, rb - 1);
        if (rb + 1 < nl.size()) {
            if (nl[rb + 1] != ':') {
                r.bad = true;
                return r;
            }
            port = nl.substr(rb + 2);
        }
    } else {
        size_t c = nl.find(':');
        r.host = nl.substr(0, c);
        if (c != std::string::npos) port = nl.substr(c + 1);
    }
    r.host = lower_ascii(r.host);
    if (!port.empty()) {
        if (!all_digits(port) || port.size() > 6 || std::atoi(port.c_str()) > 65535)
            r.bad = true;
        else
            r.port = std::atoi(port.c_str());
    }
    return r;
}

inline std::string utf8_lossy(const std::string& bytes) {
    std::string valid;
    for (size_t i = 0; i < bytes.size();) {
        size_t n = utf8_prefix(bytes, i);
        if (n > 0 && utf8_complete(bytes, i, n))
            valid.append(bytes, i, n);
        else
            valid += "\xEF\xBF\xBD";
        i += n > 0 ? n : 1;
    }
    return valid;
}

// ---- boxes.py ---------------------------------------------------------------------------------------------------------
// A name or title as a person reads it: no DVB emphasis marks or control characters, one space between words; with *lines*
// the line breaks stay (DVB's own, 0x8A, included).
inline std::string clean_text(const Json& value, bool lines = false) {
    std::string raw = value.truthy() ? py_str(value) : "";
    std::vector<char32_t> v;
    for (char32_t c : to_cps(raw)) {
        if (c == 0x8A) {
            v.push_back('\n');
            continue;
        }
        v.push_back(c);
    }
    std::vector<char32_t> w;
    for (size_t i = 0; i < v.size(); i++) {
        if (v[i] == '\r' && i + 1 < v.size() && v[i + 1] == '\n') continue;  // \r\n -> \n
        w.push_back(v[i]);
    }
    std::vector<char32_t> t;
    for (char32_t c : w) {
        if (c <= 8 || c == 0x0B || c == 0x0C || (c >= 0x0E && c <= 0x1F) || c == 0xFFFE || c == 0xFFFF) continue;
        if (c >= 0x80 && c <= 0x9F) continue;
        t.push_back(c);
    }
    auto words_of = [&](const std::vector<char32_t>& seg) {
        std::vector<std::string> out;
        std::vector<char32_t> cur;
        for (char32_t c : seg) {
            if (is_space_cp(c)) {
                if (!cur.empty()) {
                    out.push_back(from_cps(cur));
                    cur.clear();
                }
            } else
                cur.push_back(c);
        }
        if (!cur.empty()) out.push_back(from_cps(cur));
        return out;
    };
    std::string s;
    if (lines) {
        std::vector<std::string> ls;
        std::vector<char32_t> cur;
        for (char32_t c : t) {
            if (c == '\n') {
                ls.push_back(join(words_of(cur), " "));
                cur.clear();
            } else
                cur.push_back(c);
        }
        ls.push_back(join(words_of(cur), " "));
        std::string joined = join(ls, "\n");
        std::string o;
        int run = 0;
        for (size_t i = 0; i < joined.size();) {
            if (joined[i] == '\n') {
                size_t j = i;
                while (j < joined.size() && joined[j] == '\n') j++;
                o += (j - i >= 3) ? "\n\n" : joined.substr(i, j - i);
                i = j;
                (void)run;
            } else
                o += joined[i++];
        }
        s = py_strip(o);
    } else
        s = join(words_of(t), " ");
    return s == "None" ? "" : s;
}
inline int64_t stable_id(const std::string& key, std::set<int64_t>& taken) {
    int64_t sid = static_cast<int64_t>(crc32_of(key) & 0x7FFFFFFFu);
    if (sid == 0) sid = 1;
    while (taken.count(sid)) sid = sid % 0x7FFFFFFF + 1;
    taken.insert(sid);
    return sid;
}
// http://host[:port][/path] from what was typed. A bare host gets the kind's usual port.
inline std::string normalize_server(const std::string& text, int default_port) {
    std::string s = rstrip_slash(py_strip(text));
    if (s.empty()) return "";
    bool typed = s.find("://") != std::string::npos;
    if (!typed) s = "http://" + s;
    auto checked = py_urlsplit(s);
    if (!checked) throw std::runtime_error("ValueError");
    Split5 u{checked->scheme, checked->netloc, checked->path, checked->query, checked->fragment};
    HostPort hp = host_port(u.netloc);
    if (hp.bad) throw std::runtime_error("Port could not be cast to integer value");
    std::string netloc = u.netloc;
    if (!typed && hp.port < 0 && default_port != 80 && default_port != 0) netloc += ":" + std::to_string(default_port);
    Split5 o{u.scheme.empty() ? "http" : u.scheme, netloc, rstrip_slash(u.path), "", ""};
    return unsplit5(o);
}
inline std::string with_login(const std::string& url, const std::string& user, const std::string& password) {
    if (user.empty()) return url;
    auto checked = py_urlsplit(url);
    if (!checked) throw std::runtime_error("ValueError");
    Split5 u{checked->scheme, checked->netloc, checked->path, checked->query, checked->fragment};
    size_t at = u.netloc.rfind('@');
    std::string host = at == std::string::npos ? u.netloc : u.netloc.substr(at + 1);
    std::string auth = url_quote(user, "") + (password.empty() ? "" : ":" + url_quote(password, ""));
    u.netloc = auth + "@" + host;
    return unsplit5(u);
}
inline std::string xmltv_time(int64_t stamp) {
    return fmt_time(static_cast<std::time_t>(stamp), "%Y%m%d%H%M%S +0000", true);
}
inline std::string xml_escape(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '&')
            o += "&amp;";
        else if (c == '<')
            o += "&lt;";
        else if (c == '>')
            o += "&gt;";
        else
            o += c;
    }
    return o;
}
inline std::string quoteattr(const std::string& data_in) {
    std::string d = xml_escape(data_in), e;
    for (char c : d) {
        if (c == '\n')
            e += "&#10;";
        else if (c == '\r')
            e += "&#13;";
        else if (c == '\t')
            e += "&#9;";
        else
            e += c;
    }
    if (e.find('"') != std::string::npos) {
        if (e.find('\'') != std::string::npos) return "\"" + replace_all(e, "\"", "&quot;") + "\"";
        return "'" + e + "'";
    }
    return "\"" + e + "\"";
}
// XMLTV from (id, name) channels and events {channel, start, stop, title, subtitle?, desc?, category?}
inline std::string build_xmltv(const std::vector<std::pair<std::string, std::string>>& channels, std::vector<Json> events) {
    std::vector<std::string> out = {"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<tv generator-info-name=\"dopeIPTV\">"};
    for (const auto& c : channels)
        out.push_back("<channel id=" + quoteattr(c.first) + "><display-name>" + xml_escape(c.second) +
                      "</display-name></channel>");
    std::stable_sort(events.begin(), events.end(), [](const Json& a, const Json& b) {
        std::string ca = py_str(a.get("channel")), cb = py_str(b.get("channel"));
        if (ca != cb) return ca < cb;
        return a.get("start").number() < b.get("start").number();
    });
    std::set<std::pair<std::string, int64_t>> seen;
    for (const auto& ev : events) {
        std::pair<std::string, int64_t> key{py_str(ev.get("channel")), ev.get("start").integer()};
        if (seen.count(key) || ev.get("stop").number() <= ev.get("start").number() || !ev.get("title").truthy()) continue;
        seen.insert(key);
        std::string p = "<programme start=\"" + xmltv_time(ev.get("start").integer()) + "\" stop=\"" +
                        xmltv_time(ev.get("stop").integer()) + "\" channel=" + quoteattr(key.first) + "><title>" +
                        xml_escape(py_str(ev.get("title"))) + "</title>";
        if (ev.get("subtitle").truthy()) p += "<sub-title>" + xml_escape(py_str(ev.get("subtitle"))) + "</sub-title>";
        if (ev.get("desc").truthy()) p += "<desc>" + xml_escape(py_str(ev.get("desc"))) + "</desc>";
        if (ev.get("category").truthy()) p += "<category>" + xml_escape(py_str(ev.get("category"))) + "</category>";
        p += "</programme>";
        out.push_back(p);
    }
    out.push_back("</tv>\n");
    return join(out, "\n");
}
inline std::string hms3(long long secs) {
    char b[48];
    std::snprintf(b, sizeof b, "%02lld:%02lld:%02lld", secs / 3600, secs % 3600 / 60, secs % 60);
    return b;
}
inline long long box_number(const Json& v) {
    Json x = v.truthy() ? v : Json(0);
    auto f = py_float(x);
    if (!f || std::isnan(*f) || std::isinf(*f)) return 0;
    return std::max(0LL, static_cast<long long>(*f));
}
inline std::string day_of(long long stamp) {
    if (stamp <= 0) return "";
    return fmt_time(static_cast<std::time_t>(stamp), "%Y-%m-%d", false);
}
struct BoxCatalogue {
    std::vector<Json> rows, by_id, recs;
};
// What BoxClient._take builds from a kind's channels and recordings. *default_category* is tr("box_channels").
inline BoxCatalogue box_take(const std::vector<Json>& channels, const std::vector<Json>& recordings,
                             const std::string& default_category) {
    BoxCatalogue out;
    std::set<int64_t> taken;
    std::vector<std::pair<std::string, int64_t>> ids;
    std::set<std::pair<int64_t, std::string>> seen;
    for (const auto& ch : channels) {
        std::string key = py_str(or_(or_(ch.get("key"), ch.get("url")), Json("")));
        if (key.empty() || !ch.get("url").truthy()) continue;
        int64_t sid = -1;
        for (auto& p : ids)
            if (p.first == key) {
                sid = p.second;
                break;
            }
        if (sid < 0) {
            sid = stable_id(key, taken);
            ids.push_back({key, sid});
        }
        std::string cat = py_str(or_(ch.get("category"), Json(default_category)));
        if (seen.count({sid, cat})) continue;
        seen.insert({sid, cat});
        Json num = ch.get("num");
        Json shown = ((num.is_int() && num.integer() > 0) || (num.is_bool() && num.boolean()))
                         ? num
                         : Json(static_cast<int64_t>(out.by_id.size() + 1));
        Json row = Json::object();
        row.set("stream_id", sid);
        row.set("num", shown);
        std::string nm = clean_text(ch.get("name"));
        row.set("name", nm.empty() ? "?" : nm);
        row.set("stream_icon", py_str(or_(ch.get("icon"), Json(""))));
        row.set("epg_channel_id", py_str(or_(ch.get("epg_id"), Json(""))));
        row.set("category_id", cat);
        row.set("category_name", cat);
        row.set("tv_archive", 0);
        row.set("tv_archive_duration", 0);
        row.set("_url", py_str(ch.get("url")));
        row.set("_key", key);
        out.rows.push_back(row);
        bool have = false;
        for (auto& b : out.by_id)
            if (b.get("stream_id").integer() == sid) have = true;
        if (!have) out.by_id.push_back(row);
    }
    std::set<int64_t> rtaken;
    for (const auto& rec : recordings) {
        std::string key = py_str(or_(or_(rec.get("key"), rec.get("url")), Json("")));
        if (key.empty() || !rec.get("url").truthy()) continue;
        int64_t rid = stable_id(key, rtaken);
        long long secs = box_number(rec.get("secs"));
        std::string plot = clean_text(rec.get("plot"), true), channel = clean_text(rec.get("channel"));
        long long start = box_number(rec.get("start"));
        std::string day = day_of(start);
        if (day.empty()) start = 0;
        Json info = Json::object();
        info.set("plot", plot);
        info.set("description", plot);
        info.set("genre", channel);
        info.set("duration", secs ? hms3(secs) : "");
        info.set("duration_secs", static_cast<int64_t>(secs));
        info.set("releasedate", day);
        info.set("cast", "");
        info.set("director", "");
        info.set("o_name", "");
        std::string title = clean_text(rec.get("title"));
        std::string ext = py_str(or_(rec.get("ext"), Json("ts")));
        size_t a = 0;
        while (a < ext.size() && ext[a] == '.') a++;
        ext = ext.substr(a);
        Json row = Json::object();
        row.set("num", static_cast<int64_t>(out.recs.size() + 1));
        row.set("name", title.empty() ? "?" : title);
        row.set("stream_type", "movie");
        row.set("stream_id", rid);
        row.set("stream_icon", py_str(or_(rec.get("icon"), Json(""))));
        row.set("added", std::to_string(start));
        row.set("category_id", "box-recordings");
        row.set("category_ids", Json::array());
        row.set("container_extension", ext.empty() ? "ts" : ext);
        row.set("rating", "");
        row.set("rating_5based", 0);
        row.set("is_adult", 0);
        row.set("custom_sid", "");
        row.set("direct_source", "");
        row.set("_url", py_str(rec.get("url")));
        row.set("_info", info);
        out.recs.push_back(row);
    }
    std::stable_sort(out.recs.begin(), out.recs.end(), [](const Json& a, const Json& b) {
        return std::atoll(a.get_string("added").c_str()) > std::atoll(b.get_string("added").c_str());
    });
    return out;
}
// (guide id, name) of every channel that has a guide id
inline std::vector<std::pair<std::string, std::string>> guide_channels(const std::vector<Json>& by_id) {
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto& r : by_id) {
        std::string id = r.get_string("epg_channel_id");
        if (id.empty()) continue;
        bool have = false;
        for (auto& p : out)
            if (p.first == id) have = true;
        if (!have) out.push_back({id, r.get_string("name")});
    }
    return out;
}

// ---- enigma2.py ---------------------------------------------------------------------------------------------------------
inline std::vector<std::string> ref_fields(const std::string& sref) {
    std::vector<std::string> out;
    size_t i = 0;
    for (;;) {
        size_t c = sref.find(':', i);
        out.push_back(sref.substr(i, c == std::string::npos ? std::string::npos : c - i));
        if (c == std::string::npos) break;
        i = c + 1;
    }
    return out;
}
inline long long ref_flags(const std::string& sref) {
    auto f = ref_fields(sref);
    if (f.size() > 1) {
        if (auto v = py_int(Json(f[1]))) return *v;
    }
    return 0;
}
inline const long long E2_MARKER = 64, E2_NUMBERED_MARKER = 256, E2_HIDDEN = 512, E2_DIRECTORY = 7;
inline bool is_marker(const std::string& sref) {
    long long fl = ref_flags(sref);
    return (fl & E2_MARKER) && !(fl & E2_NUMBERED_MARKER);
}
inline bool is_bouquet(const std::string& sref) {
    return upper_ascii(sref).find("FROM BOUQUET") != std::string::npos || (ref_flags(sref) & E2_DIRECTORY) == E2_DIRECTORY;
}
inline std::string iptv_address(const std::string& sref) {
    auto f = ref_fields(sref);
    if (f.size() > 10) {
        static const char* types[] = {"4097", "5001", "5002", "5003", "8193", "8739"};
        bool t = false;
        for (auto x : types)
            if (f[0] == x) t = true;
        if (t || lower_ascii(f[10]).find("%3a") != std::string::npos) {
            std::string url = url_unquote(f[10]);
            if (url.find("://") != std::string::npos) return url;
        }
    }
    return "";
}
inline std::string ref_key(const std::string& sref) {
    auto f = ref_fields(sref);
    std::vector<std::string> first(f.begin(), f.begin() + std::min<size_t>(f.size(), 10));
    std::string base = upper_ascii(join(first, ":"));
    if (f.size() > 10) {
        bool zeros = true;
        for (size_t i = 3; i < 7 && i < f.size(); i++)
            if (!(f[i] == "0" || f[i].empty())) zeros = false;
        if (zeros && !f[10].empty()) return base + ":" + url_unquote(f[10]);
    }
    return base;
}
inline std::string picon_name(const std::string& sref) {
    auto f = ref_fields(sref);
    f.resize(std::min<size_t>(f.size(), 10));
    if (!f.empty() && f[0] != "1") f[0] = "1";
    std::string s = join(f, "_");
    size_t a = 0, b = s.size();
    while (a < b && s[a] == '_') a++;
    while (b > a && s[b - 1] == '_') b--;
    return upper_ascii(s.substr(a, b - a));
}
inline long long e2_int(const Json& text) {
    auto f = py_float(text);
    return (f && !std::isnan(*f) && !std::isinf(*f)) ? static_cast<long long>(*f) : 0;
}
// e2length: "45:12" (minutes:seconds), "1:02:03", or "?:??"
inline long long e2_length(const std::string& text) {
    std::string t = py_strip(text);
    std::vector<long long> nums;
    size_t i = 0;
    for (;;) {
        size_t c = t.find(':', i);
        auto v = py_int(Json(t.substr(i, c == std::string::npos ? std::string::npos : c - i)));
        if (!v) return 0;
        nums.push_back(*v);
        if (c == std::string::npos) break;
        i = c + 1;
    }
    if (nums.size() == 2) return nums[0] * 60 + nums[1];
    if (nums.size() == 3) return nums[0] * 3600 + nums[1] * 60 + nums[2];
    return 0;
}
struct BoxOptions {
    Json opts = Json::object();
    Json opt(const std::string& key, const Json& def) const {
        Json v = opts.get(key);
        return (v.is_null() || (v.is_string() && v.str().empty())) ? def : v;
    }
    bool flag(const std::string& key, bool def) const {
        Json v = opts.get(key);
        if (v.is_bool()) return v.boolean();
        if (v.is_string() && !py_strip(v.str()).empty()) {
            std::string l = lower_ascii(py_strip(v.str()));
            return l == "1" || l == "true" || l == "yes" || l == "on";
        }
        return def;
    }
    long long num(const std::string& key, long long def) const {
        Json v = opts.get(key);
        std::string s = v.is_null() && !opts.has(key) ? "" : py_strip(py_str(v));
        auto n = py_int(Json(s));
        return n ? *n : def;
    }
};
struct BoxAddress {
    std::string server, user, password;
    BoxOptions options;
    std::string login(const std::string& url) const { return with_login(url, user, password); }
    std::string url(const std::string& path) const { return server + (starts_with(path, "/") ? path : "/" + path); }
};
inline std::string e2_stream_url(const BoxAddress& box, const std::string& sref) {
    std::string direct = iptv_address(sref);
    if (!direct.empty() && box.options.flag("iptv_direct", true)) return direct;
    long long port = box.options.num("stream_port", 8001);
    std::string host = host_port(split5(box.server).netloc).host;
    if (host.find(':') != std::string::npos) host = "[" + host + "]";
    std::string ref = (ends_with(sref, ":") || !direct.empty()) ? sref : sref + ":";
    std::string url = "http://" + host + ":" + std::to_string(port) + "/" + url_quote(ref, ":%");
    return box.options.flag("stream_login", true) ? box.login(url) : url;
}
inline std::string e2_icon(const BoxAddress& box, bool openwebif, const std::string& sref) {
    if (!(openwebif && box.options.flag("picons", true))) return "";
    return box.login(box.url("/picon/" + picon_name(sref) + ".png"));
}
using E2Items = std::vector<std::pair<std::string, std::string>>;
// Bouquet items as channel rows (sub-bouquets are asked for through *services*; a throw there skips that bouquet).
inline void e2_channel_rows(const BoxAddress& box, bool openwebif, const E2Items& items, const std::string& category, int depth,
                            std::vector<Json>& out, const std::string& bref,
                            const std::function<E2Items(const std::string&)>& services, int max_depth = 3) {
    for (const auto& it : items) {
        const std::string &sref = it.first, &name = it.second;
        if (sref.empty() || is_marker(sref) || (ref_flags(sref) & E2_HIDDEN)) continue;
        if (is_bouquet(sref)) {
            if (depth < max_depth) {
                std::string sub = name.empty() ? category : category + " / " + clean_text(Json(name));
                try {
                    e2_channel_rows(box, openwebif, services(sref), sub, depth + 1, out, sref, services, max_depth);
                } catch (const std::exception&) {
                }
            }
            continue;
        }
        std::string key = ref_key(sref);
        Json row = Json::object();
        std::string direct = iptv_address(sref);
        row.set("key", key);
        row.set("name", !name.empty() ? name : (!direct.empty() ? direct : key));
        row.set("category", category);
        row.set("url", e2_stream_url(box, sref));
        row.set("icon", e2_icon(box, openwebif, sref));
        row.set("epg_id", key);
        row.set("_sref", sref);
        row.set("_bref", bref);
        out.push_back(row);
    }
}
// A recording's address and fields from /web/movielist entries already read: {filename, servicereference, title, ...} as clean
// text
inline Json e2_recording(const BoxAddress& box, const Json& m) {
    std::string path = m.get_string("e2filename");
    if (path.empty()) {
        auto f = ref_fields(m.get_string("e2servicereference"));
        std::vector<std::string> head(f.begin(), f.begin() + std::min<size_t>(f.size(), 10));
        if (f.size() <= 10)
            path = f.back();
        else {
            std::string s = m.get_string("e2servicereference");
            size_t p = 0;
            for (int n = 0; n < 10; n++) p = s.find(':', p) + 1;
            path = s.substr(p);
        }
    }
    if (!starts_with(path, "/")) return Json();
    std::string desc = m.get_string("e2description"), ext = m.get_string("e2descriptionextended");
    std::string plot = (!desc.empty() && !ext.empty() && ext != desc) ? desc + "\n\n" + ext : (!desc.empty() ? desc : ext);
    std::string url = box.url("/file?action=download&file=" + url_quote(path, "/"));
    size_t sl = path.rfind('/');
    std::string base = sl == std::string::npos ? path : path.substr(sl + 1);
    size_t dot = path.rfind('.');
    Json r = Json::object();
    std::string title = m.get_string("e2title");
    r.set("key", path);
    r.set("title", title.empty() ? base : title);
    r.set("plot", plot);
    r.set("channel", m.get_string("e2servicename"));
    r.set("start", static_cast<int64_t>(e2_int(Json(m.get_string("e2time")))));
    r.set("secs", static_cast<int64_t>(e2_length(m.get_string("e2length"))));
    r.set("ext", base.find('.') != std::string::npos ? path.substr(dot + 1) : "ts");
    r.set("url", box.login(url));
    return r;
}

// ---- tvheadend.py ---------------------------------------------------------------------------------------------------------
inline long long tvh_num(const Json& v) {
    auto f = py_float(v);
    return (f && !std::isnan(*f) && !std::isinf(*f)) ? static_cast<long long>(*f) : 0;
}
inline std::string tvh_stream_url(const BoxAddress& box, const std::string& uuid) {
    std::string url = box.url("/stream/channel/" + url_quote(uuid, ""));
    std::string profile = py_strip(py_str(box.options.opt("profile", Json(""))));
    if (!profile.empty()) url += "?profile=" + url_quote(profile, "");
    return box.login(url);
}
inline std::string tvh_icon(const BoxAddress& box, const Json& ch) {
    std::string icon = py_str(or_(ch.get("icon"), Json("")));
    if (starts_with(icon, "http://") || starts_with(icon, "https://")) return icon;
    std::string pub = py_str(or_(ch.get("icon_public_url"), Json("")));
    size_t a = 0;
    while (a < pub.size() && pub[a] == '/') a++;
    pub = pub.substr(a);
    if (!pub.empty() && !(starts_with(pub, "http://") || starts_with(pub, "https://"))) return box.login(box.url("/" + pub));
    return pub;
}
inline bool dict_truthy(const Json& ch, const char* key, bool def) {
    return ch.has(key) ? ch.get(key).truthy() : def;
}
inline std::vector<Json> tvh_rows(const BoxAddress& box, const std::vector<Json>& tag_entries, std::vector<Json> channels,
                                  const std::string& everything) {
    struct Tag {
        long long index;
        std::string name;
    };
    std::vector<std::pair<std::string, Tag>> tags;
    for (const auto& t : tag_entries) {
        if (dict_truthy(t, "enabled", true) && !t.get("internal").truthy() && t.get("uuid").truthy())
            tags.push_back({py_str(t.get("uuid")), {tvh_num(t.get("index")), clean_text(t.get("name"))}});
    }
    // dict semantics: a repeated uuid keeps its first position, last value
    std::vector<std::pair<std::string, Tag>> uniq;
    for (auto& t : tags) {
        bool f = false;
        for (auto& u : uniq)
            if (u.first == t.first) {
                u.second = t.second;
                f = true;
            }
        if (!f) uniq.push_back(t);
    }
    auto tag_of = [&](const std::string& u) -> const Tag* {
        for (auto& t : uniq)
            if (t.first == u) return &t.second;
        return nullptr;
    };
    std::vector<std::string> order;
    for (auto& t : uniq) order.push_back(t.first);
    std::stable_sort(order.begin(), order.end(), [&](const std::string& a, const std::string& b) {
        const Tag &x = *tag_of(a), &y = *tag_of(b);
        if (x.index != y.index) return x.index < y.index;
        return py_lower(x.name) < py_lower(y.name);
    });
    std::map<std::string, size_t> rank;
    for (size_t i = 0; i < order.size(); i++) rank[order[i]] = i;
    std::stable_sort(channels.begin(), channels.end(), [](const Json& a, const Json& b) {
        long long na = tvh_num(a.get("number")), nb = tvh_num(b.get("number"));
        long long ka = na ? na : 1000000000LL, kb = nb ? nb : 1000000000LL;
        if (ka != kb) return ka < kb;
        return py_lower(py_str(or_(a.get("name"), Json("")))) < py_lower(py_str(or_(b.get("name"), Json(""))));
    });
    std::vector<Json> rows;
    for (const auto& ch : channels) {
        std::string uuid = py_str(or_(ch.get("uuid"), Json("")));
        if (uuid.empty() || !dict_truthy(ch, "enabled", true)) continue;
        Json base = Json::object();
        base.set("key", uuid);
        base.set("name", or_(ch.get("name"), Json(uuid)));
        base.set("url", tvh_stream_url(box, uuid));
        base.set("icon", tvh_icon(box, ch));
        base.set("epg_id", uuid);
        base.set("num", static_cast<int64_t>(tvh_num(ch.get("number"))));
        Json r = base;
        r.set("category", everything);
        rows.push_back(r);
        std::vector<std::string> mine;
        Json ct = ch.get("tags");
        if (ct.truthy() && ct.is_array())
            for (const auto& u : ct.items()) {
                std::string us = py_str(u);
                if (u.is_string() && tag_of(us)) mine.push_back(us);
            }
        std::stable_sort(mine.begin(), mine.end(), [&](const std::string& a, const std::string& b) { return rank[a] < rank[b]; });
        for (const auto& t : mine) {
            Json rr = base;
            const std::string& nm = tag_of(t)->name;
            rr.set("category", nm.empty() ? everything : nm);
            rows.push_back(rr);
        }
    }
    return rows;
}
inline std::vector<Json> tvh_recordings(const BoxAddress& box, const std::vector<Json>& entries) {
    std::vector<Json> out;
    for (const auto& rec : entries) {
        std::string uuid = py_str(or_(rec.get("uuid"), Json("")));
        std::string rel = py_str(or_(rec.get("url"), Json(!uuid.empty() ? "dvrfile/" + uuid : "")));
        size_t a = 0;
        while (a < rel.size() && rel[a] == '/') a++;
        rel = rel.substr(a);
        if (rel.empty()) continue;
        long long start = tvh_num(rec.get("start_real")) ? tvh_num(rec.get("start_real")) : tvh_num(rec.get("start"));
        long long stop = tvh_num(rec.get("stop_real")) ? tvh_num(rec.get("stop_real")) : tvh_num(rec.get("stop"));
        long long secs = tvh_num(rec.get("duration")) ? tvh_num(rec.get("duration")) : std::max(0LL, stop - start);
        std::string title = clean_text(rec.get("disp_title")), sub = clean_text(rec.get("disp_subtitle"));
        std::string plot = clean_text(rec.get("disp_description"), true);
        if (plot.empty()) plot = clean_text(rec.get("disp_summary"), true);
        if (plot.empty()) plot = clean_text(rec.get("disp_extratext"), true);
        std::string name = py_str(or_(rec.get("filename"), Json("")));
        size_t sl = name.rfind('/');
        std::string base = sl == std::string::npos ? name : name.substr(sl + 1);
        size_t dot = name.rfind('.');
        Json r = Json::object();
        r.set("key", !uuid.empty() ? uuid : rel);
        r.set("title", (!title.empty() && !sub.empty()) ? title + " - " + sub : (!title.empty() ? title : sub));
        r.set("plot", plot);
        r.set("channel", or_(rec.get("channelname"), Json("")));
        r.set("start", static_cast<int64_t>(start));
        r.set("secs", static_cast<int64_t>(secs));
        r.set("ext", base.find('.') != std::string::npos ? name.substr(dot + 1) : "ts");
        r.set("url", box.login(box.url("/" + rel)));
        out.push_back(r);
    }
    return out;
}

// ---- hdhomerun.py -------------------------------------------------------------------------------------------------------
inline long long hdhr_major(const std::string& number) {
    std::string s = number.substr(0, number.find('.'));
    s = s.substr(0, s.find('-'));
    auto v = py_int(Json(s));
    return v ? *v : 0;
}
inline bool hdhr_flag(const Json& v) {
    std::string l = lower_ascii(py_strip(py_str(v)));
    return l == "1" || l == "true" || l == "yes";
}
inline std::vector<Json> hdhr_rows(const BoxAddress& box, const Json& lineup, const std::string& everything,
                                   const std::string& favorites_label) {
    std::string transcode = py_strip(py_str(box.options.opt("transcode", Json(""))));
    bool show_drm = box.options.flag("show_drm", false);
    std::vector<Json> rows, favs;
    for (const auto& e : lineup.is_array() ? lineup.items() : std::vector<Json>{}) {
        if (!e.is_object() || !e.get("URL").truthy()) continue;
        if (hdhr_flag(e.get("DRM")) && !show_drm) continue;
        std::string number = py_str(or_(e.get("GuideNumber"), Json("")));
        std::string url = py_str(e.get("URL"));
        if (!transcode.empty()) url += (url.find('?') != std::string::npos ? "&" : "?") + std::string("transcode=") + transcode;
        Json row = Json::object();
        row.set("key", number.empty() ? url : number);
        row.set("name", or_(e.get("GuideName"), Json(number)));
        row.set("category", everything);
        row.set("url", box.login(url));
        row.set("icon", py_str(or_(or_(e.get("ImageURL"), e.get("Logo")), Json(""))));
        row.set("epg_id", number);
        row.set("num", static_cast<int64_t>(hdhr_major(number)));
        rows.push_back(row);
        if (hdhr_flag(e.get("Favorite"))) {
            Json f = row;
            f.set("category", favorites_label);
            favs.push_back(f);
        }
        if (hdhr_flag(e.get("HD")) && box.options.flag("hd_group", false)) {
            Json f = row;
            f.set("category", "HD");
            favs.push_back(f);
        }
    }
    favs.insert(favs.end(), rows.begin(), rows.end());
    return favs;
}
inline std::string hdhr_discover_packet() {
    auto be32 = [](uint32_t v) {
        std::string s;
        for (int i = 3; i >= 0; i--) s += static_cast<char>((v >> (8 * i)) & 0xFF);
        return s;
    };
    auto tlv = [](int tag, const std::string& v) {
        return std::string(1, static_cast<char>(tag)) + std::string(1, static_cast<char>(v.size())) + v;
    };
    std::string payload = tlv(1, be32(0xFFFFFFFFu)) + tlv(2, be32(0xFFFFFFFFu));
    std::string body;
    body += static_cast<char>(0);
    body += static_cast<char>(2);
    body += static_cast<char>(payload.size() >> 8);
    body += static_cast<char>(payload.size() & 0xFF);
    body += payload;
    uint32_t c = crc32_of(body);
    std::string le;
    for (int i = 0; i < 4; i++) le += static_cast<char>((c >> (8 * i)) & 0xFF);
    return body + le;
}
// A discover reply (type 3): {"server", "kind", "device_id", "storage"}, or null
inline Json hdhr_parse_reply(const std::string& data, const std::string& ip) {
    if (data.size() < 8) return Json();
    std::string body = data.substr(0, data.size() - 4);
    uint32_t crc = 0;
    for (int i = 0; i < 4; i++) crc |= static_cast<uint32_t>(static_cast<unsigned char>(data[data.size() - 4 + i])) << (8 * i);
    if (crc32_of(body) != crc) return Json();
    auto u8 = [&](size_t i) { return static_cast<unsigned>(static_cast<unsigned char>(body[i])); };
    unsigned ptype = (u8(0) << 8) | u8(1), length = (u8(2) << 8) | u8(3);
    if (ptype != 3) return Json();
    std::map<int, std::string> tags;
    size_t pos = 4, end = std::min<size_t>(body.size(), 4 + length);
    while (pos + 2 <= end) {
        int tag = static_cast<int>(u8(pos));
        size_t ln = u8(pos + 1);
        pos += 2;
        if (ln & 0x80) {
            if (pos >= body.size()) throw std::out_of_range("index");
            ln = (ln & 0x7F) | (u8(pos) << 7);
            pos++;
        }
        tags[tag] = pos <= body.size() ? body.substr(pos, ln) : "";
        pos += ln;
    }
    unsigned dev_type = 0;
    if (tags.count(1) && tags[1].size() == 4)
        for (int i = 0; i < 4; i++) dev_type = (dev_type << 8) | static_cast<unsigned char>(tags[1][i]);
    std::string base = py_strip(utf8_lossy(tags.count(0x2A) ? tags[0x2A] : ""));
    std::string dev_id;
    if (tags.count(2) && tags[2].size() == 4) {
        static const char* hx = "0123456789ABCDEF";
        for (unsigned char ch : tags[2]) {
            dev_id += hx[ch >> 4];
            dev_id += hx[ch & 15];
        }
    }
    Json r = Json::object();
    r.set("server", base.empty() ? "http://" + ip : base);
    r.set("kind", "hdhomerun");
    r.set("device_id", dev_id);
    r.set("storage", dev_type == 5);
    return r;
}

}  // namespace arm
