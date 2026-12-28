// The Settings screen's rows and what they do to mpv (Armchair's prefs.py). The table itself is generated from the Python file
// (prefs_data.h, tools/gen_prefs_data.py); the functions are ported by hand and checked against the Python by run.sh.
#pragma once
#ifndef PCRE2_CODE_UNIT_WIDTH
#define PCRE2_CODE_UNIT_WIDTH 8
#endif
#include <pcre2.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
#include "catalog_logic.h"
#include "json_value.h"
#include "prefs_data.h"

namespace arm::prefs {

// ---- lookups in the generated tables ----
template <class V> inline const V* find_in(const std::vector<std::pair<std::string, V>>& t, const std::string& k) {
    for (const auto& kv : t)
        if (kv.first == k) return &kv.second;
    return nullptr;
}
inline std::string pair_get(const Pairs& t, const std::string& k, const std::string& dflt = "") {
    const std::string* v = find_in(t, k);
    return v ? *v : dflt;
}

inline const Setting* by_id(const std::string& id) {
    for (const auto& s : SETTINGS)
        if (s.id == id) return &s;
    return nullptr;
}
inline const Page* page_info(const std::string& section) {
    for (const auto& p : SECTIONS)
        if (p.id == section) return &p;
    for (const auto& p : SUBSECTIONS)
        if (p.id == section) return &p;
    return nullptr;
}
inline Pairs& font_names() {
    static Pairs f = {{"default", "System default"}};
    return f;
}
// Offer the fonts of FONT_CANDIDATES that this computer has.
inline void set_fonts(const std::vector<std::string>& installed) {
    std::set<std::string> have;
    for (const auto& f : installed) have.insert(py_lower(f));
    Pairs out = {{"default", "System default"}};
    for (const auto& f : FONT_CANDIDATES)
        if (have.count(py_lower(f))) out.push_back({f, f});
    font_names() = out;
}
// Settings whose choices are filled in here, not in the table (nullptr: use the table's)
inline const Pairs* own_choices(const std::string& id) {
    static const Pairs none;
    if (id == "recdir") return &none;
    if (id == "font") return &font_names();
    if (id == "corners") return &CORNER_NAMES;
    if (id == "theme") return &THEMES;
    if (id == "accent") return &ACCENTS;
    if (id == "decoder") return &DECODER_NAMES;
    if (id == "epgshift") return &SHIFT_NAMES;
    if (id == "cbg") return &CUSTOM_BG;
    if (id == "csurface") return &CUSTOM_SURFACE;
    if (id == "ctext") return &CUSTOM_TEXT;
    if (id == "caccent") return &CUSTOM_ACCENT;
    return nullptr;
}

struct Row : Setting {
    std::string group;
};

inline std::vector<Row> rows_for(const std::string& section) {
    std::vector<Row> rows;
    for (const auto& s : SETTINGS)
        if (s.section == section) {
            Row r;
            static_cast<Setting&>(r) = s;
            rows.push_back(r);
        }
    if (const auto* order = find_in(PAGE_ORDER, section)) {
        if (!order->empty()) {
            auto pos = [&](const std::string& id) {
                for (size_t i = 0; i < order->size(); i++)
                    if ((*order)[i] == id) return i;
                return order->size();
            };
            std::stable_sort(rows.begin(), rows.end(), [&](const Row& a, const Row& b) { return pos(a.id) < pos(b.id); });
        }
    }
    for (auto& r : rows) {
        if (const Pairs* oc = own_choices(r.id)) r.choices = *oc;
        r.group = pair_get(GROUPS, r.id);
    }
    return rows;
}
inline Json row_json(const Row& r) {
    Json o = Json::object();
    o.set("id", Json(r.id));
    o.set("section", Json(r.section));
    o.set("label", Json(r.label));
    o.set("kind", Json(r.kind));
    Json ch = Json::array();
    for (const auto& c : r.choices) {
        Json p = Json::array();
        p.push(Json(c.first));
        p.push(Json(c.second));
        ch.push(p);
    }
    o.set("choices", ch);
    o.set("default", Json(r.def));
    o.set("help", Json(r.help));
    o.set("group", Json(r.group));
    return o;
}
inline std::string label_of(const Pairs& choices, const std::string& value) {
    for (const auto& c : choices)
        if (c.first == value) return c.second;
    return value;
}
// The next (d=1) or previous (d=-1) choice, wrapping round.
inline std::string step(const Pairs& choices, const std::string& value, int d) {
    if (choices.empty()) return value;
    long n = static_cast<long>(choices.size()), i = 0;
    for (long k = 0; k < n; k++)
        if (choices[static_cast<size_t>(k)].first == value) {
            i = k;
            break;
        }
    long j = ((i + d) % n + n) % n;
    return choices[static_cast<size_t>(j)].first;
}

// ---- colours ----
// "#1A2B3C", "1a2b3c" or "abc" as "#1a2b3c"; "" when it is not a colour.
inline std::string clean_hex(const std::string& text) {
    std::string t = py_lower(py_strip(text));
    size_t k = 0;
    while (k < t.size() && t[k] == '#') k++;
    t = t.substr(k);
    auto hex = [](const std::string& s) {
        for (char c : s)
            if (!std::isxdigit(static_cast<unsigned char>(c)) || std::isupper(static_cast<unsigned char>(c))) return false;
        return true;
    };
    if (t.size() == 3 && hex(t)) {
        std::string d;
        for (char c : t) {
            d += c;
            d += c;
        }
        t = d;
    }
    return t.size() == 6 && hex(t) ? "#" + t : "";
}

// ---- what the choices mean for mpv ----
inline std::string audio_filter(const std::string& norm, double centre_db, int channels = 0) {
    std::vector<std::string> parts;
    if (centre_db != 0 && channels >= 6) {
        double c = 0.707 * std::pow(10.0, centre_db / 20.0), s = 0.707, k = 1.0 / (1.0 + c + s);
        char b[400];
        std::snprintf(b, sizeof b, "aformat=channel_layouts=5.1,pan=stereo|FL=%.4f*FL+%.4f*FC+%.4f*BL|FR=%.4f*FR+%.4f*FC+%.4f*BR",
                      k, k * c, k * s, k, k * c, k * s);
        parts.push_back(b);
    }
    if (const std::string* n = find_in(NORMALISERS, norm)) parts.push_back(*n);
    if (parts.empty()) return "";
    std::string out = "lavfi=[";
    for (size_t i = 0; i < parts.size(); i++) out += (i ? "," : "") + parts[i];
    return out + "]";
}
// (levelling, dialogue boost in dB) from the stored choices; both off while audio is passed through
inline std::pair<std::string, double> audio_settings(const Json& v) {
    auto get = [&](const char* k, const char* d) { return v.has(k) ? py_str(v.get(k)) : std::string(d); };
    if (get("passthrough", "off") != "off") return {"off", 0.0};
    std::string norm = get("normalise", "off");
    double db = 0.0;
    Json c = v.has("centre") ? v.get("centre") : Json("0");
    if (auto f = py_float(c)) db = *f;
    return {norm, db};
}
inline long long to_int(const std::string& s) {
    auto n = py_int(Json(s));
    if (!n) throw std::invalid_argument("invalid literal for int(): '" + s + "'");
    return *n;
}
// What the stored values mean for mpv; a missing value is its default. Only options the choices change come back ("Automatic"
// leaves mpv's own).
inline Json mpv_options(const Json& v) {
    auto get = [&](const char* k) -> std::string {
        if (v.has(k)) return py_str(v.get(k));
        const Setting* s = by_id(k);
        if (!s) throw std::out_of_range(k);
        return s->def;
    };
    Json out = Json::object();
    std::string alang = get("alang"), slang = get("slang"), slang2 = get("slang2");
    if (alang != "auto") out.set("alang", Json(alang));
    std::vector<std::string> subs;
    for (const auto& x : {slang, slang2})
        if (x != "auto" && std::find(subs.begin(), subs.end(), x) == subs.end()) subs.push_back(x);
    if (!subs.empty()) {
        std::string j;
        for (size_t i = 0; i < subs.size(); i++) j += (i ? "," : "") + subs[i];
        out.set("slang", Json(j));
    }
    out.set("sub-visibility", Json(get("subs") == "on" ? "yes" : "no"));
    out.set("sub-ass-override", Json("strip"));
    if (std::string f = get("subfont"); f != "system" && !f.empty()) out.set("sub-font", Json(f));
    out.set("sub-font-size", Json(static_cast<int64_t>(54)));
    // Open Sans runs about a tenth bigger than the fonts this size was chosen with, so "100%" is trimmed to look the same
    const double face = get("subfont") == "Open Sans" ? 0.9 : 1.0;
    out.set("sub-scale", Json(static_cast<double>(to_int(get("subsize"))) / 100.0 * face));
    std::string sp = get("subpos");
    out.set("sub-pos", Json(static_cast<int64_t>(sp == "low"      ? 97
                                                 : sp == "mid"    ? 93
                                                 : sp == "high"   ? 88
                                                 : sp == "higher" ? 82
                                                                  : 97)));
    out.set("sub-color", Json(pair_get(COLOUR_HEX, get("subcolour"), "#FFFFFF")));
    if (get("subbox") == "on") {
        out.set("sub-back-color", Json("#B3000000"));
        out.set("sub-border-style", Json("background-box"));
    } else {
        out.set("sub-back-color", Json("#00000000"));
        out.set("sub-border-style", Json("outline-and-shadow"));
    }
    std::string a = get("aspect");
    out.set("keepaspect", Json(a == "stretch" ? "no" : "yes"));
    out.set("video-aspect-override", Json(a == "auto" || a == "stretch" ? "-1" : a));
    out.set("deinterlace", Json(get("deinterlace") == "on" ? "yes" : "no"));
    out.set("tone-mapping", Json(get("tonemap")));
    out.set("audio-spdif", Json(pair_get(SPDIF, get("passthrough"))));
    std::string nb = get("netbuf");
    if (nb != "auto") {
        out.set("cache-secs", Json(static_cast<int64_t>(to_int(nb))));
        out.set("demuxer-readahead-secs", Json(static_cast<int64_t>(to_int(nb))));
    }
    out.set("demuxer-lavf-o",
            Json(get("reconnect") == "on"
                     ? "reconnect=1,reconnect_streamed=1,reconnect_on_network_error=1,reconnect_delay_max=5,fflags=+nobuffer"
                     : "fflags=+nobuffer"));
    std::string rw = get("rewind");
    if (rw != "auto") {
        long long back = to_int(rw) * 60;
        out.set("demuxer-max-back-bytes", Json(std::to_string(back) + "MiB"));
        // Python's floor division, for a negative figure too
        long long q = back / 4;
        if (back % 4 != 0 && back < 0) q--;
        out.set("demuxer-max-bytes", Json(std::to_string(std::max<long long>(96, q)) + "MiB"));
    }
    if (get("rewinddisk") == "on") {
        out.set("cache-on-disk", Json("yes"));
        if (rw == "auto") out.set("demuxer-max-back-bytes", Json("4096MiB"));
    }
    return out;
}

// ---- lines shown in Settings ----
inline std::string with_commas(long long n) {
    std::string d = std::to_string(n < 0 ? -n : n), o;
    for (size_t i = 0; i < d.size(); i++) {
        if (i && (d.size() - i) % 3 == 0) o += ',';
        o += d[i];
    }
    return (n < 0 ? "-" : "") + o;
}
inline std::string describe_library(const Json& res) {
    if (!res.truthy()) return "The provider gave no lists";
    std::vector<std::string> parts, gaps;
    for (auto kl : {std::pair<const char*, const char*>{"live", "Live"}, {"movies", "Movies"}, {"shows", "Shows"}}) {
        Json r = res.get(kl.first);
        if (!r.truthy()) continue;
        parts.push_back(std::string(kl.second) + " " + with_commas(py_int(r.get("all")).value_or(0)));
        long long o = py_int(r.get("only_in_categories")).value_or(0);
        if (o) gaps.push_back(with_commas(o) + " " + py_lower(kl.second));
    }
    std::string line;
    for (size_t i = 0; i < parts.size(); i++) line += (i ? ", " : "") + parts[i];
    if (gaps.empty()) return line + " - none missing";
    std::string g;
    for (size_t i = 0; i < gaps.size(); i++) g += (i ? ", " : "") + gaps[i];
    return line + " (missing from All: " + g + ")";
}
inline std::string describe_account(const Json& info, double now) {
    Json ui = or_(info.get("user_info"), Json::object());
    if (!ui.truthy()) return "No account details from this provider";
    std::vector<std::string> parts;
    parts.push_back(py_str(or_(ui.get("status"), Json("Unknown"))));
    std::string exp = py_str(or_(ui.get("exp_date"), Json("")));
    bool digits = !exp.empty() && std::all_of(exp.begin(), exp.end(), [](unsigned char c) { return c >= '0' && c <= '9'; });
    if (digits && std::stoll(exp) > 0) {
        long long e = std::stoll(exp);
        double left = (static_cast<double>(e) - now) / 86400;
        std::time_t t = static_cast<std::time_t>(e);
        std::tm tm{};
        gmtime_r(&t, &tm);
        char day[32];
        std::strftime(day, sizeof day, "%Y-%m-%d", &tm);
        parts.push_back(left >= 0
                            ? std::string("Expires ") + day + " (" + std::to_string(static_cast<long long>(left)) + " days left)"
                            : std::string("Expired ") + day);
    } else if (!exp.empty())
        parts.push_back("Expires " + exp);
    else
        parts.push_back("No expiry");
    Json mx = ui.get("max_connections");
    if (!(mx.is_null() || (mx.is_string() && mx.str().empty())))
        parts.push_back("Connections " + py_str(or_(ui.get("active_cons"), Json(static_cast<int64_t>(0)))) + " / " + py_str(mx));
    std::string out;
    for (size_t i = 0; i < parts.size(); i++) out += (i ? "  \xE2\x80\xA2  " : "") + parts[i];
    return out;
}
inline std::string path_join(const std::string& a, const std::string& b) {
    if (!b.empty() && b[0] == '/') return b;
    if (a.empty() || a.back() == '/') return a + b;
    return a + "/" + b;
}
// The folders a recording can go to, in the order Left / Right steps through them; *current* stays in the list.
inline std::vector<std::string> rec_folders(const std::string& home, const std::string& current = "",
                                            const std::vector<std::string>& mounts = {}) {
    std::vector<std::string> all = {path_join(path_join(home, "Videos"), "Recordings"), path_join(home, "Videos"),
                                    path_join(home, "Recordings"), path_join(home, "Downloads"), path_join(home, "Documents")};
    for (const auto& m : mounts) all.push_back(path_join(m, "Recordings"));
    if (!current.empty() && std::find(all.begin(), all.end(), current) == all.end()) all.push_back(current);
    std::vector<std::string> out;
    for (auto& p : all)
        if (std::find(out.begin(), out.end(), p) == out.end()) out.push_back(p);
    return out;
}
inline std::string tidy_path(const std::string& path, const std::string& home) {
    if (path == home || (path.size() > home.size() && path.compare(0, home.size() + 1, home + "/") == 0))
        return "~" + path.substr(home.size());
    return path;
}
inline std::pair<std::string, std::string> text_hint(const std::string& sid) {
    std::pair<std::string, std::string> h;
    if (const auto* p = find_in(TEXT_HINTS, sid)) h = *p;
    return {h.first, h.second + (h.second.empty() ? "" : "   ") + "Enter saves   Esc cancels   Leave it empty to clear it"};
}
inline std::vector<std::string> parse_prefixes(const std::string& text) {
    std::string t = py_strip(text);
    if (std::find(LEGACY_CLEAN.begin(), LEGACY_CLEAN.end(), t) != LEGACY_CLEAN.end()) return {};
    std::vector<std::string> out;
    std::string cur;
    auto flush = [&] {
        std::string s = py_strip(cur);
        if (!s.empty()) out.push_back(s);
        cur.clear();
    };
    for (char c : text) {
        if (c == ',' || c == '\n')
            flush();
        else
            cur += c;
    }
    flush();
    return out;
}

// ---- tidying channel names with your own entries (PCRE2 stands in for Python's re) ----
struct Rx {
    pcre2_code* code = nullptr;
    explicit Rx(const std::string& pattern, uint32_t flags = PCRE2_CASELESS) {
        int err;
        PCRE2_SIZE off;
        code = pcre2_compile(reinterpret_cast<PCRE2_SPTR>(pattern.c_str()), pattern.size(), PCRE2_UTF | PCRE2_UCP | flags, &err,
                             &off, nullptr);
    }
    Rx(const Rx&) = delete;
    Rx& operator=(const Rx&) = delete;
    Rx(Rx&& o) noexcept : code(o.code) { o.code = nullptr; }
    ~Rx() {
        if (code) pcre2_code_free(code);
    }
    bool ok() const { return code != nullptr; }
    // the whole match and the groups of the first match at or after `from`; nullopt: no match
    std::optional<std::vector<std::pair<size_t, size_t>>> match_at(const std::string& text, size_t from = 0,
                                                                   bool anchored = false) const {
        pcre2_match_data* md = pcre2_match_data_create_from_pattern(code, nullptr);
        int rc = pcre2_match(code, reinterpret_cast<PCRE2_SPTR>(text.data()), text.size(), from, anchored ? PCRE2_ANCHORED : 0,
                             md, nullptr);
        std::optional<std::vector<std::pair<size_t, size_t>>> out;
        if (rc >= 0) {
            const PCRE2_SIZE* ov = pcre2_get_ovector_pointer(md);
            uint32_t n = pcre2_get_ovector_count(md);
            std::vector<std::pair<size_t, size_t>> g;
            for (uint32_t i = 0; i < n; i++) g.push_back({ov[2 * i], ov[2 * i + 1]});
            out = std::move(g);
        }
        pcre2_match_data_free(md);
        return out;
    }
    // re.sub("", text, count): count 0 = all matches
    std::string sub(const std::string& text, int count = 0) const { return replace(text, "", count); }
    // re.sub(pattern, fn, text): fn gets the text of the whole match and of each group ("" for a group that did not take part)
    std::string replace_fn(const std::string& text, const std::function<std::string(const std::vector<std::string>&)>& fn) const {
        std::string out;
        size_t pos = 0, copied = 0;
        while (pos <= text.size()) {
            auto m = match_at(text, pos);
            if (!m) break;
            size_t s = (*m)[0].first, e = (*m)[0].second;
            std::vector<std::string> g;
            for (auto& pr : *m) g.push_back(pr.first == std::string::npos ? "" : text.substr(pr.first, pr.second - pr.first));
            out.append(text, copied, s - copied);
            out += fn(g);
            copied = e;
            if (e == s) {
                if (s >= text.size()) break;
                size_t len = 1;
                unsigned char c = static_cast<unsigned char>(text[s]);
                if (c >= 0xF0)
                    len = 4;
                else if (c >= 0xE0)
                    len = 3;
                else if (c >= 0xC0)
                    len = 2;
                out.append(text, s, len);
                copied = s + len;
                pos = s + len;
            } else
                pos = e;
        }
        out.append(text, copied, std::string::npos);
        return out;
    }
    // re.sub(pattern, repl, text, count) with a plain replacement text
    std::string replace(const std::string& text, const std::string& repl, int count = 0) const {
        pcre2_match_data* md = pcre2_match_data_create_from_pattern(code, nullptr);
        std::string out;
        size_t pos = 0, copied = 0;
        int n = 0;
        while (pos <= text.size() && (count == 0 || n < count)) {
            int rc = pcre2_match(code, reinterpret_cast<PCRE2_SPTR>(text.data()), text.size(), pos, 0, md, nullptr);
            if (rc < 0) break;
            const PCRE2_SIZE* ov = pcre2_get_ovector_pointer(md);
            size_t s = ov[0], e = ov[1];
            out.append(text, copied, s - copied);
            out += repl;
            copied = e;
            n++;
            if (e == s) {  // an empty match: step over one character
                if (s >= text.size()) break;
                size_t len = 1;
                unsigned char c = static_cast<unsigned char>(text[s]);
                if (c >= 0xF0)
                    len = 4;
                else if (c >= 0xE0)
                    len = 3;
                else if (c >= 0xC0)
                    len = 2;
                out.append(text, s, len);
                copied = s + len;
                pos = s + len;
            } else
                pos = e;
        }
        out.append(text, copied, std::string::npos);
        pcre2_match_data_free(md);
        return out;
    }
};
inline std::string re_escape(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (std::string("()[]{}?*+-|^$\\.&~# \t\n\r\v\f").find(c) != std::string::npos) o += '\\';
        o += c;
    }
    return o;
}
inline const char* TAIL() {
    return "(?:\\s*[\\])|]\\s*[:\\-\\x{2013}\\x{bb}|]?\\s*|\\s*[:|\\x{bb}]\\s*|\\s+[-\\x{2013}]\\s+|\\s+)";
}
inline const char* HEAD() {
    return "(?:\\s*[\\[(|]\\s*|\\s*[:\\-\\x{2013}\\x{bb}|]\\s*|\\s+[-\\x{2013}]\\s+|\\s+)";
}
struct EntryRx {
    std::unique_ptr<Rx> start, end;
};
inline EntryRx entry_rx(const std::string& entry) {
    EntryRx r;
    if (entry.size() >= 3 && std::tolower(static_cast<unsigned char>(entry[0])) == 'r' &&
        std::tolower(static_cast<unsigned char>(entry[1])) == 'e' && entry[2] == ':') {
        auto s = std::make_unique<Rx>(entry.substr(3));
        if (s->ok()) r.start = std::move(s);
        return r;
    }
    auto cps = to_cps(entry);
    bool word = py_isalnum_cp(cps.back()), head_word = py_isalnum_cp(cps.front());
    r.start = std::make_unique<Rx>(std::string("^\\s*[\\[(|]?\\s*") + re_escape(entry) + (word ? TAIL() : "\\s*"));
    r.end =
        std::make_unique<Rx>((head_word ? std::string(HEAD()) : std::string("\\s*")) + re_escape(entry) + "\\s*[\\])|]?\\s*$");
    return r;
}
// A name with your entries taken off its start or end; a name that would come out empty is left as it was.
inline std::string clean_with(const std::string& name, const std::vector<std::string>& entries) {
    std::string out = name;
    for (const auto& e : entries) {
        EntryRx r = entry_rx(e);
        if (!r.start || !r.start->ok()) continue;
        if (!r.end) {  // a pattern: wherever it matches
            std::string tidy = py_strip(r.start->sub(out));
            if (!tidy.empty()) out = tidy;
            continue;
        }
        for (Rx* rx : {r.start.get(), r.end.get()}) {
            std::string tidy = rx->sub(out, 1);
            if (tidy != out && !py_strip(tidy).empty()) {
                out = py_strip(tidy);
                break;
            }
        }
    }
    std::string res = py_strip(out);
    return res.empty() ? name : res;
}

// ---- small policies ----
inline std::string group_order_for(const std::string& sortby) {
    return sortby == "name" ? "az" : sortby == "size" ? "size" : "provider";
}
constexpr int LIGHT_MEM_MB = 4096, LIGHT_CPUS = 2;
inline int mem_total_mb(const std::string& path = "/proc/meminfo") {
    std::ifstream f(path);
    std::string line;
    while (std::getline(f, line)) {
        if (line.compare(0, 9, "MemTotal:") == 0) {
            auto n = py_int(Json(py_strip(line.substr(9)).substr(0, py_strip(line.substr(9)).find_first_of(" \t"))));
            return n ? static_cast<int>(*n / 1024) : 0;
        }
    }
    return static_cast<int>(plat::total_memory_mb());  // Windows asks the system instead
}
inline bool is_light(const std::string& mode, int mem_mb, int cpus) {
    if (mode == "on") return true;
    if (mode == "off") return false;
    return (0 < mem_mb && mem_mb < LIGHT_MEM_MB) || (0 < cpus && cpus <= LIGHT_CPUS);
}
// The channels of one group in the chosen order. *favs* holds the dump() of each favourite id.
inline std::vector<Json> order_channels(std::vector<Json> rows, const std::string& sortby, const std::set<std::string>& favs,
                                        bool favfirst) {
    if (sortby == "name")
        std::stable_sort(rows.begin(), rows.end(), [](const Json& a, const Json& b) {
            return py_lower(py_str(a.has("name") ? a.get("name") : Json(""))) <
                   py_lower(py_str(b.has("name") ? b.get("name") : Json("")));
        });
    if (favfirst)
        std::stable_sort(rows.begin(), rows.end(), [&](const Json& a, const Json& b) {
            return (favs.count(a.get("id").dump()) == 0) < (favs.count(b.get("id").dump()) == 0);
        });
    return rows;
}
// The audio track to switch to for "Pick the surround track": the most channels among the preferred language; none when nothing
// is better.
inline std::optional<long long> surround_pick(const Json& tracks, const std::string& alang = "auto") {
    std::vector<Json> audio;
    for (const auto& t : tracks.items())
        if (t.is_object() && t.get("type").is_string() && t.get("type").str() == "audio") audio.push_back(t);
    if (audio.size() < 2) return std::nullopt;
    if (alang != "auto") {
        std::string pre;
        {
            auto c = to_cps(py_lower(alang));
            if (c.size() > 2) c.resize(2);
            pre = from_cps(c);
        }
        std::vector<Json> same;
        for (const auto& t : audio)
            if (starts_with(py_lower(py_str(or_(t.get("lang"), Json("")))), pre)) same.push_back(t);
        if (!same.empty()) audio = same;
    }
    auto ch = [](const Json& t) -> long long {
        auto n = py_int(or_(t.get("demux-channel-count"), Json(static_cast<int64_t>(0))));
        return n ? *n : 0;
    };
    const Json* best = &audio[0];
    for (const auto& t : audio)
        if (ch(t) > ch(*best)) best = &t;
    const Json* cur = nullptr;
    for (const auto& t : audio)
        if (t.get("selected").truthy()) {
            cur = &t;
            break;
        }
    if (ch(*best) == 0 || (cur && ch(*cur) >= ch(*best))) return std::nullopt;
    long long id = py_int(or_(best->get("id"), Json(static_cast<int64_t>(0)))).value_or(0);
    if (!id) return std::nullopt;
    return id;
}
inline std::string describe_totals(long long live = 0, long long movies = 0, long long shows = 0) {
    std::string out;
    auto add = [&](long long n, const char* one, const char* many) {
        if (!n) return;
        if (!out.empty()) out += "  \xE2\x80\xA2  ";
        out += with_commas(n) + " " + (n == 1 ? one : many);
    };
    add(live, "channel", "channels");
    add(movies, "movie", "movies");
    add(shows, "show", "shows");
    return out;
}
// What describe_totals' stored form ("live,movies,shows") holds; {} when unreadable.
inline Json parse_totals(const std::string& text) {
    std::vector<std::string> p;
    std::string cur;
    for (char c : text) {
        if (c == ',') {
            p.push_back(cur);
            cur.clear();
        } else
            cur += c;
    }
    p.push_back(cur);
    if (p.size() != 3) return Json::object();
    long long v[3];
    for (int i = 0; i < 3; i++) {
        auto n = py_int(Json(p[static_cast<size_t>(i)]));
        if (!n) return Json::object();
        v[i] = *n;
    }
    Json o = Json::object();
    o.set("live", Json(static_cast<int64_t>(v[0])));
    o.set("movies", Json(static_cast<int64_t>(v[1])));
    o.set("shows", Json(static_cast<int64_t>(v[2])));
    return o;
}

}  // namespace arm::prefs
