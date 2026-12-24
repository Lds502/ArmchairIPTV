// The pure parts of the catalogue logic (backend.py): the guide's time blocks, category grouping by country and by
// content, row builders, file details, playlist forms. Rows are Json objects in the shape the Python dicts have.
// Text rules follow Python's for ASCII and Latin-1; case changes beyond that are not applied (noted where it matters).
#pragma once
#include "platform.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "case_table.h"
#include "catalog_tables.h"
#include "client_logic.h"
#include "json_value.h"
#include "search.h"

namespace arm {

struct SourceError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// ---- code points and character classes ---------------------------------------------------------------------------
inline std::vector<char32_t> to_cps(const std::string& s) {
    std::vector<char32_t> out;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        int n = c < 0x80 ? 0 : (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : (c >> 3) == 30 ? 3 : 0;
        char32_t cp = n == 0 ? c : (c & (0x3F >> n));
        if (n > 0 && i + n >= s.size()) {
            out.push_back(c);
            i++;
            continue;
        }
        for (int k = 1; k <= n; k++) cp = (cp << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3F);
        out.push_back(cp);
        i += n + 1;
    }
    return out;
}
inline std::string from_cps(const std::vector<char32_t>& v, size_t a = 0, size_t b = std::string::npos) {
    std::string o;
    for (size_t i = a; i < v.size() && i < b; i++) put_utf8(o, static_cast<unsigned>(v[i]));
    return o;
}
inline bool is_space_cp(char32_t c) {  // Python's str.isspace / regex \s
    return (c >= 9 && c <= 13) || (c >= 0x1C && c <= 0x20) || c == 0x85 || c == 0xA0 || c == 0x1680 ||
           (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000;
}
inline bool is_word_cp(char32_t c) {  // regex \w: letters, digits and _ (beyond ASCII: anything that is not punctuation or space)
    if (c < 0x80) return std::isalnum(static_cast<int>(c)) || c == '_';
    if (is_space_cp(c)) return false;
    if (c < 0xC0) return c == 0xAA || c == 0xB5 || c == 0xBA || c == 0xB2 || c == 0xB3 || c == 0xB9 || (c >= 0xBC && c <= 0xBE);
    if (c == 0xD7 || c == 0xF7) return false;
    if (c >= 0x2000 && c <= 0x2BFF) return false;  // general punctuation, symbols, arrows, shapes
    if (c >= 0x3000 && c <= 0x303F) return false;
    if (c >= 0x1F000 && c <= 0x1FAFF) return false;  // emoji
    return true;
}
// Python's str.strip(): the whitespace above, both ends.
inline std::string py_strip(const std::string& s) {
    auto v = to_cps(s);
    size_t a = 0, b = v.size();
    while (a < b && is_space_cp(v[a])) a++;
    while (b > a && is_space_cp(v[b - 1])) b--;
    return from_cps(v, a, b);
}
namespace detail {
inline bool in_ranges(const CpRange* r, size_t n, char32_t c) {
    size_t lo = 0, hi = n;
    while (lo < hi) {
        size_t m = (lo + hi) / 2;
        if (c < r[m].lo)
            hi = m;
        else if (c > r[m].hi)
            lo = m + 1;
        else
            return true;
    }
    return false;
}
}  // namespace detail
// str.lower(): every character through Python's table, "İ" as "i" plus a combining dot, and a capital sigma at the end of a word
// as "ς".
inline std::string py_lower(const std::string& s) {
    bool ascii = true;
    for (unsigned char c : s)
        if (c >= 0x80) {
            ascii = false;
            break;
        }
    if (ascii) {
        std::string t = s;
        for (auto& c : t)
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
        return t;
    }
    auto v = to_cps(s);
    constexpr size_t NI = sizeof(CASE_IGNORABLE) / sizeof(CASE_IGNORABLE[0]), NC = sizeof(CASED) / sizeof(CASED[0]);
    constexpr size_t NL = sizeof(LOWER_MAP) / sizeof(LOWER_MAP[0]);
    auto ign = [&](char32_t c) { return detail::in_ranges(CASE_IGNORABLE, NI, c); };
    std::vector<char32_t> out;
    out.reserve(v.size() + 2);
    for (size_t i = 0; i < v.size(); i++) {
        char32_t c = v[i];
        if (c == 0x130) {
            out.push_back('i');
            out.push_back(0x307);
            continue;
        }
        if (c == 0x3A3) {
            size_t j = i;
            bool before = false;
            while (j > 0) {
                j--;
                if (!ign(v[j])) {
                    before = v[j] == 0x3A3 || detail::in_ranges(CASED, NC, v[j]);
                    break;
                }
            }
            bool after = false;
            for (size_t k = i + 1; k < v.size(); k++) {
                if (!ign(v[k])) {
                    after = v[k] == 0x3A3 || detail::in_ranges(CASED, NC, v[k]);
                    break;
                }
            }
            out.push_back(before && !after ? 0x3C2 : 0x3C3);
            continue;
        }
        size_t lo = 0, hi = NL;
        char32_t r = c;
        while (lo < hi) {
            size_t m = (lo + hi) / 2;
            if (c < LOWER_MAP[m].from)
                hi = m;
            else if (c > LOWER_MAP[m].from)
                lo = m + 1;
            else {
                r = LOWER_MAP[m].to;
                break;
            }
        }
        out.push_back(r);
    }
    return from_cps(out);
}
// str.isalnum() for one character.
inline bool py_isalnum_cp(char32_t c) {
    return detail::in_ranges(ALNUM, sizeof(ALNUM) / sizeof(ALNUM[0]), c);
}
// str.casefold(): the full case folding, one character at a time ("ß" becomes "ss").
inline std::string py_casefold(const std::string& s) {
    constexpr size_t NF = sizeof(FOLD_MAP) / sizeof(FOLD_MAP[0]);
    auto v = to_cps(s);
    std::vector<char32_t> out;
    out.reserve(v.size());
    for (char32_t c : v) {
        size_t lo = 0, hi = NF;
        bool hit = false;
        while (lo < hi) {
            size_t m = (lo + hi) / 2;
            if (c < FOLD_MAP[m].from)
                hi = m;
            else if (c > FOLD_MAP[m].from)
                lo = m + 1;
            else {
                for (int k = 0; k < 3 && FOLD_MAP[m].to[k]; k++) out.push_back(FOLD_MAP[m].to[k]);
                hit = true;
                break;
            }
        }
        if (!hit) out.push_back(c);
    }
    return from_cps(out);
}
inline std::string py_title(const std::string& s) {  // first letter of each run of letters upper case, the rest lower
    auto v = to_cps(s);
    bool in_word = false;
    std::string out;
    for (char32_t c : v) {
        bool letter = c < 0x80 ? std::isalpha(static_cast<int>(c)) != 0 : is_word_cp(c) && c != 0xB5;
        if (letter) {
            std::string ch = from_cps({c});
            out += in_word ? fold(ch)
                           : (c < 0x80 ? std::string(1, static_cast<char>(std::toupper(static_cast<int>(c))))
                              : (c >= 0xE0 && c <= 0xFE && c != 0xF7) ? from_cps({static_cast<char32_t>(c - 0x20)})
                              : c == 0xFF                             ? std::string("\xC5\xB8")
                                                                      : ch);
            in_word = true;
        } else {
            out += from_cps({c});
            in_word = false;
        }
    }
    return out;
}
inline size_t cp_len(const std::string& s) {
    return to_cps(s).size();
}
inline std::string cp_prefix(const std::string& s, size_t n) {
    return from_cps(to_cps(s), 0, n);
}

// ---- Python values from Json ----------------------------------------------------------------------------------------
inline std::string py_float_repr(double d) {
    if (std::isnan(d)) return "nan";
    if (std::isinf(d)) return d < 0 ? "-inf" : "inf";
    char buf[40];
    for (int p = 1; p <= 17; p++) {
        std::snprintf(buf, sizeof buf, "%.*e", p - 1, d);
        if (std::strtod(buf, nullptr) == d) break;
    }
    // buf is d.ddde[+-]XX with the shortest digits; lay it out as repr() does
    std::string m = buf;
    size_t e = m.find('e');
    std::string mant = m.substr(0, e);
    int exp10 = std::atoi(m.c_str() + e + 1);
    bool neg = mant[0] == '-';
    if (neg) mant.erase(0, 1);
    std::string digits;
    for (char c : mant)
        if (c != '.') digits += c;
    while (digits.size() > 1 && digits.back() == '0') digits.pop_back();
    std::string out;
    if (exp10 >= -4 && exp10 < 16) {
        if (exp10 >= 0) {
            std::string ip = digits.substr(0, std::min<size_t>(digits.size(), exp10 + 1));
            while (ip.size() < static_cast<size_t>(exp10 + 1)) ip += '0';
            std::string fp = digits.size() > static_cast<size_t>(exp10 + 1) ? digits.substr(exp10 + 1) : "0";
            out = ip + "." + fp;
        } else
            out = "0." + std::string(-exp10 - 1, '0') + digits;
    } else {
        out = digits.substr(0, 1) + (digits.size() > 1 ? "." + digits.substr(1) : "");
        char eb[16];
        std::snprintf(eb, sizeof eb, "e%c%02d", exp10 < 0 ? '-' : '+', std::abs(exp10));
        out += eb;
    }
    return (neg ? "-" : "") + out;
}
inline std::string py_repr(const Json& j);
inline std::string py_str(const Json& j) {
    switch (j.type()) {
    case Json::Null: return "None";
    case Json::Bool: return j.boolean() ? "True" : "False";
    case Json::Int: return j.is_big() ? j.big_digits() : std::to_string(j.integer());
    case Json::Double: return py_float_repr(j.number());
    case Json::String: return j.str();
    default: return py_repr(j);
    }
}
inline std::string py_repr(const Json& j) {
    if (j.is_string()) {
        const std::string& s = j.str();
        char q = (s.find('\'') != std::string::npos && s.find('"') == std::string::npos) ? '"' : '\'';
        std::string o(1, q);
        for (char c : s) {
            if (c == q || c == '\\') {
                o += '\\';
                o += c;
            } else if (c == '\n')
                o += "\\n";
            else if (c == '\r')
                o += "\\r";
            else if (c == '\t')
                o += "\\t";
            else
                o += c;
        }
        return o + q;
    }
    if (j.is_array()) {
        std::string o = "[";
        for (size_t i = 0; i < j.size(); i++) o += (i ? ", " : "") + py_repr(j.at(i));
        return o + "]";
    }
    if (j.is_object()) {
        std::string o = "{";
        bool first = true;
        for (const auto& kv : j.members()) {
            o += (first ? "" : ", ") + py_repr(Json(kv.first)) + ": " + py_repr(kv.second);
            first = false;
        }
        return o + "}";
    }
    return py_str(j);
}
// Python's int() and float() read any Unicode decimal digit (Arabic-Indic, Devanagari, full-width ...) as its ASCII value.
inline std::string fold_digits(const std::string& s) {
    bool ascii = true;
    for (unsigned char c : s)
        if (c >= 0x80) {
            ascii = false;
            break;
        }
    if (ascii) return s;
    static const char32_t zeros[] = {0x0660, 0x06F0, 0x07C0, 0x0966, 0x09E6, 0x0A66, 0x0AE6, 0x0B66, 0x0BE6, 0x0C66,
                                     0x0CE6, 0x0D66, 0x0DE6, 0x0E50, 0x0ED0, 0x0F20, 0x1040, 0x1090, 0x17E0, 0x1810,
                                     0x1946, 0x19D0, 0x1A80, 0x1A90, 0x1B50, 0x1BB0, 0x1C40, 0x1C50, 0xA620, 0xA8D0,
                                     0xA900, 0xA9D0, 0xA9F0, 0xAA50, 0xABF0, 0xFF10, 0x104A0};
    std::vector<char32_t> v = to_cps(s);
    for (auto& c : v) {
        for (char32_t z : zeros)
            if (c >= z && c < z + 10) {
                c = U'0' + (c - z);
                break;
            }
        if (c >= 0x1D7CE && c <= 0x1D7FF) c = U'0' + (c - 0x1D7CE) % 10;
    }
    return from_cps(v);
}
// int(x) as Python takes it from a JSON value; nullopt where it raises (TypeError / ValueError).
inline std::optional<long long> py_int(const Json& j) {
    switch (j.type()) {
    case Json::Bool: return j.boolean() ? 1 : 0;
    case Json::Int: return j.integer();
    case Json::Double: {
        double d = j.number();
        if (std::isnan(d) || std::isinf(d)) return std::nullopt;
        return static_cast<long long>(d);
    }
    case Json::String: {
        std::string s = fold_digits(py_strip(j.str()));
        size_t i = 0;
        bool neg = false;
        if (i < s.size() && (s[i] == '+' || s[i] == '-')) {
            neg = s[i] == '-';
            i++;
        }
        if (i >= s.size()) return std::nullopt;
        long long v = 0;
        bool prev_us = true;  // no leading underscore, none doubled, none trailing
        for (; i < s.size(); i++) {
            char c = s[i];
            if (c == '_') {
                if (prev_us) return std::nullopt;
                prev_us = true;
                continue;
            }
            if (c < '0' || c > '9') return std::nullopt;
            prev_us = false;
            if (v > 922337203685477579LL) return std::nullopt;  // beyond 64 bits: left to the caller
            v = v * 10 + (c - '0');
        }
        if (prev_us) return std::nullopt;
        return neg ? -v : v;
    }
    default: return std::nullopt;
    }
}
inline std::optional<double> py_float(const Json& j) {
    switch (j.type()) {
    case Json::Bool: return j.boolean() ? 1.0 : 0.0;
    case Json::Int:
    case Json::Double: return j.number();
    case Json::String: {
        std::string s = fold_digits(py_strip(j.str()));
        if (s.empty()) return std::nullopt;
        std::string t;
        for (size_t i = 0; i < s.size(); i++) {  // underscores between digits are allowed
            if (s[i] == '_') {
                if (i == 0 || i + 1 >= s.size() || !std::isdigit(static_cast<unsigned char>(s[i - 1])) ||
                    !std::isdigit(static_cast<unsigned char>(s[i + 1])))
                    return std::nullopt;
                continue;
            }
            t += s[i];
        }
        std::string low = lower_ascii(t);
        for (char c : low)
            if (!(std::isdigit(static_cast<unsigned char>(c)) || c == '+' || c == '-' || c == '.' || c == 'e' || low == "inf" ||
                  low == "nan" || low == "+inf" || low == "-inf" || low == "infinity" || low == "-infinity" ||
                  low == "+infinity" || low == "+nan" || low == "-nan"))
                return std::nullopt;
        char* end = nullptr;
        double d = std::strtod(t.c_str(), &end);
        if (end == t.c_str() || *end != '\0') return std::nullopt;
        return d;
    }
    default: return std::nullopt;
    }
}
// Python's ==: True equals 1, 1 equals 1.0.
inline bool py_eq(const Json& a, const Json& b) {  // Python's ==: True equals 1, 1 equals 1.0
    auto numlike = [](const Json& j) { return j.is_number() || j.is_bool(); };
    if (numlike(a) && numlike(b)) return a.number() == b.number();
    if (a.type() != b.type()) return false;
    if (a.is_array()) {
        if (a.size() != b.size()) return false;
        for (size_t i = 0; i < a.size(); i++)
            if (!py_eq(a.at(i), b.at(i))) return false;
        return true;
    }
    if (a.is_object()) {
        if (a.size() != b.size()) return false;
        for (auto& kv : a.members()) {
            const Json* q = b.find(kv.first);
            if (!q || !py_eq(kv.second, *q)) return false;
        }
        return true;
    }
    return a == b;
}
// Ids already met, by py_eq.
class IdSet {
public:
    bool add(const Json& id) { return ids_.insert(id).second; }  // false when it was there already
    bool has(const Json& id) const { return ids_.count(id) != 0; }

private:
    struct Hash {
        size_t operator()(const Json& j) const {
            if (j.is_number() || j.is_bool()) return std::hash<double>()(j.number());
            return j.is_string() ? std::hash<std::string>()(j.str()) : static_cast<size_t>(j.type());
        }
    };
    struct Same {
        bool operator()(const Json& a, const Json& b) const { return py_eq(a, b); }
    };
    std::unordered_set<Json, Hash, Same> ids_;
};
// x or y chains: the first truthy value.
inline Json or_(const Json& a, const Json& b) {
    return a.truthy() ? a : b;
}

// ---- the guide's time arithmetic -----------------------------------------------------------------------------------
inline double py_fmod(double a, double b) {
    double r = std::fmod(a, b);
    if (r != 0 && ((r < 0) != (b < 0))) r += b;
    return r;
}
inline double half_hour(double ts) {
    return ts - py_fmod(ts, 1800);
}
inline const char* NO_INFO = "No information";
inline Json gap_block(double a, double b) {
    Json g = Json::object();
    g.set("title", NO_INFO);
    g.set("desc", "");
    g.set("start", a);
    g.set("stop", b);
    g.set("bs", a);
    g.set("gap", true);
    return g;
}
inline std::vector<Json> fill_gaps(std::vector<Json> progs, double lo, double hi) {
    std::stable_sort(progs.begin(), progs.end(),
                     [](const Json& x, const Json& y) { return x.get("start").number() < y.get("start").number(); });
    std::vector<Json> out;
    double cur = lo;
    for (const auto& p : progs) {
        double start = p.get("start").number(), stop = p.get("stop").number();
        if (stop <= cur || start >= hi) continue;
        double bs = std::max(start, cur);
        if (bs > cur) out.push_back(gap_block(cur, bs));
        Json b = p;
        b.set("bs", bs);
        b.set("gap", false);
        out.push_back(b);
        cur = stop;
    }
    if (cur < hi) out.push_back(gap_block(cur, hi));
    return out;
}
inline int block_index(const std::vector<Json>& blocks, double t) {
    for (size_t i = 0; i < blocks.size(); i++)
        if (blocks[i].get("bs").number() <= t && t < blocks[i].get("stop").number()) return static_cast<int>(i);
    return (!blocks.empty() && t >= blocks.back().get("stop").number()) ? static_cast<int>(blocks.size()) - 1 : 0;
}
// Where left (-1) / right (+1) takes the guide's time cursor. nullopt: nothing further left.
inline std::optional<double> step_cursor(const std::vector<Json>& blocks, double t, int direction) {
    if (blocks.empty()) return direction < 0 ? std::nullopt : std::optional<double>(t);
    int i = block_index(blocks, t);
    const Json& cur = blocks[i];
    double cbs = cur.get("bs").number(), cstop = cur.get("stop").number();
    if (direction < 0 && cur.get("gap").truthy() && cstop - cbs > 1800) {
        double nt = t - 1800;
        if (cbs <= nt && nt < cstop) return nt;
    }
    int j = i + direction;
    if (j < 0) return std::nullopt;
    if (j >= static_cast<int>(blocks.size())) return t;
    const Json& nb = blocks[j];
    double nbs = nb.get("bs").number(), nstop = nb.get("stop").number();
    if (direction < 0 && nb.get("gap").truthy() && nstop - nbs > 1800) return std::max(nbs, nstop - 1800);
    return nbs;
}

// ---- ids, channels -----------------------------------------------------------------------------------------------
inline const char* FAV_ID = "__fav__";
inline const char* ALL_ID = "__all__";  // "All channels" in live TV, "All movies" / "All shows" in the film and show lists
inline const char* RECENT_ID = "__recent__";
inline const std::string FAV_LIST = "__fav__:";
inline bool is_fav_id(const Json& cid) {
    std::string s = py_str(cid);
    return s == FAV_ID || starts_with(s, FAV_LIST);
}

// int(v) where that works, else v itself unless None or "" (then null).
inline Json ident_of(const Json& v) {
    if (auto n = py_int(v)) return Json(static_cast<int64_t>(*n));
    if (v.is_null() || (v.is_string() && v.str().empty())) return Json();
    return v;
}
inline bool is_divider(const std::string& name) {
    std::string s = py_strip(name);
    size_t n = 0;
    while (n < s.size() && (s[n] == '#' || s[n] == '*' || s[n] == '=' || s[n] == '_' || s[n] == '~' || s[n] == '-')) n++;
    return n >= 3;
}
// A provider row (or a stored favourite/history row) as one channel; null for a row that is not one.
inline Json chan_of(const Json& row) {
    if (!row.is_object()) return Json();
    Json key = row.get("stream_id");
    Json cid = ident_of(key);
    if (cid.is_null()) return Json();
    long long num = 0;
    if (Json n = row.get("num"); n.truthy()) {
        if (auto v = py_int(n)) num = *v;
    }
    Json nm = or_(row.get("name"), cid);
    std::string name = py_strip(py_str(nm));
    if (is_divider(name)) return Json();
    Json c = Json::object();
    c.set("id", cid);
    c.set("key", key);
    c.set("num", static_cast<int64_t>(num));
    c.set("name", name);
    c.set("icon", py_str(or_(row.get("stream_icon"), Json(""))));
    c.set("raw", row);
    return c;
}
inline void rebase_nums(std::vector<Json>& chans) {
    long long low = 0;
    bool any = false;
    for (auto& c : chans) {
        long long n = c.get("num").integer();
        if (n > 0 && (!any || n < low)) {
            low = n;
            any = true;
        }
    }
    if (!any || low <= 1) return;
    for (auto& c : chans) {
        long long n = c.get("num").integer();
        if (n > 0) c.set("num", static_cast<int64_t>(n - (low - 1)));
    }
}
inline int find_by_number(const std::vector<Json>& rows, long long number) {
    for (size_t i = 0; i < rows.size(); i++) {
        Json n = rows[i].get("num");
        if (n.is_number() && n.number() == static_cast<double>(number)) return static_cast<int>(i);
    }
    return -1;
}
inline std::vector<Json> order_vod_cats(std::vector<Json> cats, const std::string& mode) {
    if (mode == "az")
        std::stable_sort(cats.begin(), cats.end(), [](const Json& a, const Json& b) {
            return fold(py_str(or_(a.get("name"), Json("")))) < fold(py_str(or_(b.get("name"), Json(""))));
        });
    return cats;
}

// ---- addresses of artwork --------------------------------------------------------------------------------------------
// (image\.tmdb\.org/t/p/)(?:w\d+|h\d+|original)(/)  ->  \1<size>\2   (case-insensitive when *icase*)
inline std::string tmdb_resize(const std::string& url, const std::string& size, bool icase, bool with_h_and_original) {
    static const std::string host = "image.tmdb.org/t/p/";
    std::string out;
    size_t i = 0;
    while (i < url.size()) {
        bool match = false;
        if (url.size() - i >= host.size()) {
            std::string seg = url.substr(i, host.size());
            if (icase ? lower_ascii(seg) == host : seg == host) {
                size_t j = i + host.size(), k = j;
                if (k < url.size() && ((icase ? std::tolower(static_cast<unsigned char>(url[k])) : url[k]) == 'w' ||
                                       ((url[k] == 'h' || (icase && url[k] == 'H')) && with_h_and_original))) {
                    k++;
                    size_t d = k;
                    while (k < url.size() && url[k] >= '0' && url[k] <= '9') k++;
                    if (k > d && k < url.size() && url[k] == '/') {
                        out += seg + size;
                        i = k;
                        match = true;
                    }
                } else if (with_h_and_original && url.compare(j, 8, "original") == 0 && j + 8 < url.size() && url[j + 8] == '/') {
                    out += seg + size;
                    i = j + 8;
                    match = true;
                } else if (with_h_and_original && icase && lower_ascii(url.substr(j, 8)) == "original" && j + 8 < url.size() &&
                           url[j + 8] == '/') {
                    out += seg + size;
                    i = j + 8;
                    match = true;
                }
            }
        }
        if (!match) out += url[i++];
    }
    return out;
}
inline std::string art_url(const std::string& url, const std::string& size = "w500") {
    return url.empty() ? url : tmdb_resize(url, size, true, true);
}
inline std::string shrink_art(const std::string& url, const std::string& kind = "poster") {
    return tmdb_resize(url, kind == "backdrop" ? "w1280" : "w342", false, true);
}

// ---- text of errors and forms ------------------------------------------------------------------------------------------
// An error text with the account's name and password taken out.
inline std::string scrub(const std::string& text) {
    std::string t;
    size_t i = 0;
    static const char* names[] = {"username", "password", "user", "pass"};
    while (i < text.size()) {
        bool did = false;
        bool boundary =
            i == 0 || !is_word_cp(static_cast<unsigned char>(text[i - 1]) < 0x80 ? static_cast<char32_t>(text[i - 1]) : 0x100);
        if (boundary)
            for (const char* n : names) {
                size_t L = std::char_traits<char>::length(n);
                if (lower_ascii(text.substr(i, L)) == n && i + L < text.size() && text[i + L] == '=') {
                    size_t k = i + L + 1, v = k;
                    while (k < text.size() && !(text[k] == '&' || text[k] == '\'' || text[k] == '"' || text[k] == ')' ||
                                                is_space_cp(static_cast<unsigned char>(text[k]))))
                        k++;
                    if (k > v) {
                        t += text.substr(i, L) + "=***";
                        i = k;
                        did = true;
                        break;
                    }
                }
            }
        if (!did) t += text[i++];
    }
    // /(live|movie|series|timeshift)/[^/\s]+/[^/\s]+/
    std::string out;
    for (size_t p = 0; p < t.size();) {
        bool did = false;
        if (t[p] == '/')
            for (const char* k : {"live", "movie", "series", "timeshift"}) {
                size_t L = std::char_traits<char>::length(k);
                if (t.compare(p + 1, L, k) == 0 && p + 1 + L < t.size() && t[p + 1 + L] == '/') {
                    size_t a = p + 2 + L, b = a;
                    auto seg = [&](size_t& q) {
                        size_t s0 = q;
                        while (q < t.size() && t[q] != '/' && !is_space_cp(static_cast<unsigned char>(t[q]))) q++;
                        return q > s0 && q < t.size() && t[q] == '/';
                    };
                    if (seg(b)) {
                        size_t c = b + 1;
                        if (seg(c)) {
                            out += std::string("/") + k + "/***/***/";
                            p = c + 1;
                            did = true;
                            break;
                        }
                    }
                }
            }
        if (!did) out += t[p++];
    }
    return out;
}
inline std::string normal_mac(const std::string& text) {
    std::string hexd;
    for (char c : text)
        if (std::isxdigit(static_cast<unsigned char>(c))) hexd += c;
    if (hexd.size() != 12) return "";
    for (char c : text)
        if (!(std::isxdigit(static_cast<unsigned char>(c)) || c == ':' || c == '-' || c == '.' ||
              is_space_cp(static_cast<unsigned char>(c))))
            return "";
    std::string o;
    for (size_t i = 0; i < 12; i += 2) {
        if (i) o += ':';
        o += hexd.substr(i, 2);
    }
    for (auto& c : o) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return o;
}
// The guide links typed in one field: split at [\s,;|]+ when https?:// follows.
inline std::vector<std::string> split_guide_links(const std::string& text) {
    std::string t = py_strip(text);
    std::vector<std::string> out;
    if (t.empty()) return out;
    auto ahead = [&](size_t p) {
        std::string l = t.substr(p, 8);
        return starts_with(l, "http://") || starts_with(l, "https://");
    };
    auto sep = [&](char c) { return c == ',' || c == ';' || c == '|' || is_space_cp(static_cast<unsigned char>(c)); };
    size_t start = 0, i = 0;
    while (i < t.size()) {
        if (sep(t[i])) {
            size_t j = i;
            while (j < t.size() && sep(t[j])) j++;
            // the run may give back characters so the lookahead can hold: take the longest prefix of the run that is followed by
            // http(s)://
            size_t cut = std::string::npos;
            for (size_t e = j; e > i; e--)
                if (e <= t.size() && ahead(e) && (e == j || sep(t[e]))) {
                    cut = e;
                    break;
                }
            if (cut != std::string::npos) {
                std::string piece = py_strip(t.substr(start, i - start));
                if (!piece.empty()) out.push_back(piece);
                start = cut;
                i = cut;
                continue;
            }
            i = j;
        } else
            i++;
    }
    std::string last = py_strip(t.substr(start));
    if (!last.empty()) out.push_back(last);
    return out;
}
inline std::string web_address(std::string server) {
    if (server.find("://") == std::string::npos) server = "http://" + server;
    UrlParts p = url_split(server);
    if (p.netloc.empty() || p.netloc.find(' ') != std::string::npos || p.netloc.find('\t') != std::string::npos)
        throw SourceError("That doesn't look like a web address.");
    return rstrip_slash(server);
}
inline const std::pair<const char*, const char*> REFRESH_CHOICES[] = {
    {"never", "Never"},        {"startup", "At startup"}, {"2h", "Every 2 hours"}, {"6h", "Every 6 hours"},
    {"12h", "Every 12 hours"}, {"24h", "Daily"},          {"1w", "Weekly"}};
// /(player_api\.php|get\.php|panel_api\.php|c)/?$  removed (case-insensitive), once, at the end of the path
inline std::string strip_api_tail(const std::string& path) {
    std::string low = lower_ascii(path);
    for (const char* t : {"/player_api.php", "/get.php", "/panel_api.php", "/c"}) {
        std::string tail = t;
        for (const std::string& with : {tail + "/", tail})
            if (ends_with(low, with)) return path.substr(0, path.size() - with.size());
    }
    return path;
}
inline Json playlist_record(const std::string& name, const std::string& kind, const std::string& server, const std::string& user,
                            const std::string& pw, const std::string& mac, const std::string& epg, const std::string& refresh) {
    Json r = Json::object();
    r.set("name", name);
    r.set("kind", kind);
    r.set("server", server);
    r.set("username", user);
    r.set("password", pw);
    r.set("mac", mac);
    r.set("epg_url", epg);
    r.set("refresh", refresh);
    return r;
}
// A playlist record from what was typed in the sign-in form. Throws SourceError, in words, for anything that cannot work.
inline Json build_playlist(std::string server, std::string username = "", std::string password = "", std::string name = "",
                           std::string kind = "auto", std::string mac = "", std::string epg_url = "",
                           std::string refresh = "never") {
    for (std::string* s : {&server, &username, &password, &name, &mac, &epg_url}) *s = py_strip(*s);
    {
        std::string joined;
        for (auto& l : split_guide_links(epg_url)) joined += (joined.empty() ? "" : " ") + l;
        epg_url = joined;
    }
    kind = lower_ascii(py_strip(kind.empty() ? "auto" : kind));
    if (kind.empty()) kind = "auto";
    if (kind != "auto" && kind != "xtream" && kind != "m3u" && kind != "stalker")
        throw SourceError("Unknown playlist type " + py_repr(Json(kind)) + ".");
    bool known = false;
    for (auto& rc : REFRESH_CHOICES)
        if (refresh == rc.first) known = true;
    if (!known) refresh = "never";
    if (server.empty())
        throw SourceError(kind == "stalker" ? "Enter the portal address."
                                            : "Enter the server address or the playlist link your provider gave you.");
    if (kind == "stalker") {
        server = web_address(server);
        mac = normal_mac(mac);
        if (mac.empty()) throw SourceError("Enter the box's MAC address, like 00:1A:79:12:34:56.");
        std::string nl = url_split(server).netloc;
        size_t at = nl.rfind('@');
        std::string host = at == std::string::npos ? nl : nl.substr(at + 1);
        return playlist_record(name.empty() ? host : name, kind, server, "", "", mac, epg_url, refresh);
    }
    if (server.find(' ') != std::string::npos && server.find("://") == std::string::npos)
        throw SourceError("That address has a space in it.");
    std::string result = "xtream";
    if (auto got = detect_provider_link(server)) {
        result = got->kind;
        server = got->server;
        if (username.empty()) username = got->username;
        if (password.empty()) password = got->password;
    } else if (starts_with(server, "/") || starts_with(lower_ascii(server), "file:")) {
        result = "m3u";
    } else if (kind == "m3u") {
        result = "m3u";
        server = web_address(server);
    } else {
        server = web_address(server);
        UrlParts p = url_split(server);
        std::string path = rstrip_slash(strip_api_tail(p.path));
        server = p.scheme + "://" + p.netloc + path;
        if (username.empty() || password.empty())
            throw SourceError(
                "Enter a username and password, or paste the full link your provider gave you (it already contains them).");
    }
    std::string label = name;
    if (label.empty()) {
        if (result != "m3u") {
            size_t sl = server.rfind("//");
            std::string t = sl == std::string::npos ? server : server.substr(sl + 2);
            label = t.substr(0, t.find('/'));
        } else {
            size_t sl = server.rfind('/');
            std::string t = sl == std::string::npos ? server : server.substr(sl + 1);
            label = t.empty() ? "Playlist" : t;
        }
    }
    bool x = result == "xtream";
    return playlist_record(label, result, server, x ? username : "", x ? password : "", "", epg_url, refresh);
}

// ---- the provider's clock ------------------------------------------------------------------------------------------------
// Seconds the provider's wall clock is ahead of UTC (time_now against timestamp_now), or nullopt.
inline std::optional<double> server_clock_offset(const Json& info) {
    Json si = info.get("server_info");
    if (!si.is_object()) return std::nullopt;
    auto real = py_float(si.get("timestamp_now"));
    if (!real) return std::nullopt;
    std::string t = py_str(si.get("time_now"));
    // %Y-%m-%d %H:%M:%S exactly: a 4-digit year, 1-2 digit fields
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
    int Y = 0, M = 0, D = 0, h = 0, m = 0, s = 0;
    bool ok = num(4, 4, Y) && lit('-') && num(1, 2, M) && lit('-') && num(1, 2, D);
    if (ok) {
        size_t w = p;
        while (p < t.size() && is_space_cp(static_cast<unsigned char>(t[p]))) p++;
        ok = p > w && num(1, 2, h) && lit(':') && num(1, 2, m) && lit(':') && num(1, 2, s);
    }
    if (!ok || p != t.size()) return std::nullopt;
    static const int md[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    bool leap = (Y % 4 == 0 && (Y % 100 != 0 || Y % 400 == 0));
    if (Y < 1 || M < 1 || M > 12 || D < 1 || D > md[M - 1] + (M == 2 && leap) || h > 23 || m > 59 || s > 59) return std::nullopt;
    // days since 1970-01-01
    long long y = Y - (M <= 2);
    long long era = (y >= 0 ? y : y - 399) / 400, yoe = y - era * 400;
    long long doy = (153 * (M + (M > 2 ? -3 : 9)) + 2) / 5 + D - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    long long days = era * 146097 + doe - 719468;
    double off = static_cast<double>(days * 86400 + h * 3600 + m * 60 + s) - *real;
    off = std::nearbyint(off / 900) * 900;
    if (std::fabs(off) <= 14 * 3600) return off;
    return std::nullopt;
}
// "host:port" when the provider says streams come from somewhere other than where its API was reached, else "".
inline std::string stream_note(const std::string& api_server, const Json& info) {
    Json si = info.get("server_info");
    if (!si.is_object()) si = Json::object();
    std::string host = lower_ascii(py_strip(py_str(or_(si.get("url"), Json("")))));
    size_t sc = host.rfind("://");
    if (sc != std::string::npos) host = host.substr(sc + 3);
    host = host.substr(0, host.find('/'));
    host = host.substr(0, host.find(':'));
    std::string port = py_strip(py_str(or_(si.get("port"), Json(""))));
    UrlParts u = url_split(api_server);
    std::string nl = u.netloc;
    size_t at = nl.rfind('@');
    if (at != std::string::npos) nl = nl.substr(at + 1);
    std::string ahost, aport;
    if (!nl.empty() && nl[0] == '[') {
        size_t rb = nl.find(']');
        if (rb == std::string::npos) return "";
        ahost = nl.substr(1, rb - 1);
        aport = nl.substr(rb + 1);
        if (!aport.empty() && aport[0] == ':')
            aport.erase(0, 1);
        else if (!aport.empty())
            return "";
    } else {
        size_t c = nl.find(':');
        ahost = nl.substr(0, c);
        if (c != std::string::npos) aport = nl.substr(c + 1);
    }
    ahost = lower_ascii(ahost);
    if (!aport.empty()) {
        if (!all_digits(aport) || std::atoi(aport.c_str()) > 65535 || aport.size() > 5) return "";
    }
    std::string api_port = aport.empty() ? (u.scheme == "https" ? "443" : "80") : std::to_string(std::atoi(aport.c_str()));
    if (host.empty() || ahost.empty()) return "";
    if (host == ahost && (port.empty() || port == api_port)) return "";
    return port.empty() ? host : host + ":" + port;
}
inline std::string udp_proxy_url(const std::string& url, std::string proxy) {
    proxy = py_strip(proxy);
    size_t sc = proxy.rfind("://");
    if (sc != std::string::npos) proxy = proxy.substr(sc + 3);
    proxy = py_strip(proxy);
    while (!proxy.empty() && proxy.front() == '/') proxy.erase(0, 1);
    while (!proxy.empty() && proxy.back() == '/') proxy.pop_back();
    std::string low = lower_ascii(url);
    std::string scheme = starts_with(low, "udp://") ? "udp" : starts_with(low, "rtp://") ? "rtp" : "";
    if (proxy.empty() || scheme.empty()) return url;
    std::string rest = url.substr(6);
    if (!rest.empty() && rest[0] == '@') rest.erase(0, 1);
    if (!rest.empty() && rest.back() == '\n') rest.pop_back();  // $ also matches before one final newline
    if (rest.empty() || rest.find('\n') != std::string::npos) return url;
    return "http://" + proxy + "/" + scheme + "/" + rest;
}

// ---- grouping the provider's categories by country and by content ---------------------------------------------------------
template <size_t N> inline const char* table_get(const std::pair<const char*, const char*> (&t)[N], const std::string& k) {
    for (const auto& kv : t)
        if (k == kv.first) return kv.second;
    return nullptr;
}
inline bool in_country_names(const std::string& code) {
    return table_get(COUNTRY_NAMES, code) != nullptr;
}

// ("UK", "SPORT") for "UK| SPORT"; ("", name) when there is no prefix.
inline std::pair<std::string, std::string> split_country(const std::string& name) {
    auto v = to_cps(name);
    auto sep_a = [](char32_t c) { return c == '|' || c == ':' || c == ']' || c == ')' || c == '-' || c == 0x2013; };
    auto sep_b = [](char32_t c) { return c == '|' || c == ':' || c == ']' || c == ')'; };
    auto upper = [](char32_t c) { return c >= 'A' && c <= 'Z'; };
    size_t i = 0;
    while (i < v.size() && (is_space_cp(v[i]) || v[i] == '|' || v[i] == '[' || v[i] == '(')) i++;
    size_t run = 0;
    while (i + run < v.size() && upper(v[i + run])) run++;
    auto after_ws = [&](size_t p, auto sep) {
        while (p < v.size() && is_space_cp(v[p])) p++;
        return p < v.size() && sep(v[p]);
    };
    size_t len = 0;
    for (size_t L = std::min<size_t>(run, 3); L >= 2; L--)
        if (after_ws(i + L, sep_a)) {
            len = L;
            break;
        }
    if (!len)
        for (size_t L = std::min<size_t>(run, 8); L >= 4; L--)
            if (after_ws(i + L, sep_b)) {
                len = L;
                break;
            }
    if (!len) return {"", name};
    size_t p = i + len;
    while (p < v.size() && is_space_cp(v[p])) p++;
    p++;  // the separator
    while (p < v.size() && is_space_cp(v[p])) p++;
    std::vector<char32_t> rest(v.begin() + p, v.end());
    // (.*)$ : . does not match a newline, and $ allows one newline at the very end
    auto nl = std::find(rest.begin(), rest.end(), char32_t('\n'));
    if (nl != rest.end()) {
        if (nl + 1 != rest.end()) return {"", name};
        rest.pop_back();
    }
    std::string grp2 = from_cps(rest);
    if (py_strip(grp2).empty()) return {"", name};
    std::string code = from_cps(v, i, i + len);
    if (const char* a = table_get(CODE_ALIASES, code)) code = a;
    std::string tail = py_strip(grp2);
    size_t fe = 0;
    while (fe < tail.size() && std::isalpha(static_cast<unsigned char>(tail[fe]))) fe++;
    std::string first = tail.substr(0, fe);
    std::string named;
    if (fe) {
        if (const char* n = table_get(NAME_TO_CODE, [&] {
                std::string u = first;
                for (auto& c : u) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                return u;
            }()))
            named = n;
    }
    bool exact = fe > 0 && fe == tail.size();
    auto lstrip_seps = [](const std::string& t) {
        size_t a = 0;
        while (a < t.size()) {
            if (t[a] == ' ' || t[a] == '-' || t[a] == '|' || t[a] == ':')
                a++;
            else if (t.compare(a, 3, "\xE2\x80\x93") == 0)
                a += 3;
            else
                break;
        }
        return t.substr(a);
    };
    if (!named.empty() && !in_country_names(code)) {
        std::string r = lstrip_seps(tail.substr(fe));
        return {named, r.empty() ? tail : r};
    }
    if (!named.empty() && named != code && in_country_names(code) && (exact || (code == "UK" && named == "UA"))) {
        std::string r = lstrip_seps(tail.substr(fe));
        return {named, r.empty() ? tail : r};
    }
    return {code, tail};
}
inline std::string content_code(const std::string& label) {
    std::string o, low = lower_ascii(label);
    bool dash = false;
    for (char c : low) {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
            if (dash && !o.empty()) o += '-';
            dash = false;
            o += c;
        } else
            dash = true;
    }
    return "c:" + o;
}
inline const std::string CONTENT_FALLBACK = "General";
// label for a content code, "" when it is not one
inline std::string content_name(const std::string& code) {
    for (const auto& r : CONTENT_RULES)
        if (content_code(r.label) == code) return r.label;
    if (code == content_code(CONTENT_FALLBACK)) return CONTENT_FALLBACK;
    return "";
}
inline bool word_boundary_before(const std::vector<char32_t>& t, size_t i) {
    return i == 0 || !is_word_cp(t[i - 1]);
}
// regex search of \b<word> (or \b<word>\b when it ends in \b) in an already lower-cased text
inline bool search_word(const std::string& text, std::string w) {
    bool tail_b = ends_with(w, "\\b");
    if (tail_b) w.resize(w.size() - 2);
    auto t = to_cps(text), p = to_cps(w);
    for (size_t i = 0; i + p.size() <= t.size(); i++) {
        if (!std::equal(p.begin(), p.end(), t.begin() + i)) continue;
        // \b before: the pattern begins with a word character, so there must be a non-word character (or start) before it
        if (!word_boundary_before(t, i)) continue;
        if (tail_b) {
            size_t e = i + p.size();
            if (e < t.size() && is_word_cp(t[e])) continue;
        }
        return true;
    }
    return false;
}
inline std::string classify(const std::string& name) {
    auto sc = split_country(name);
    std::string text = py_lower(sc.second.empty() ? name : sc.second);
    for (const auto& r : CONTENT_RULES)
        for (const char* const* w = r.words; *w; w++) {
            std::string word = *w;
            if (word[0] == '^') {
                if (search_word(text, word.substr(1))) return r.label;
            } else if (text.find(word) != std::string::npos)
                return r.label;
        }
    return CONTENT_FALLBACK;
}
inline std::string group_label(const std::string& code) {
    std::string n = content_name(code);
    if (!n.empty()) return n;
    if (const char* c = table_get(COUNTRY_NAMES, code)) return c;
    return cp_len(code) < 4 ? code : py_title(code);
}
inline std::string lower_name(const Json& e) {
    return py_lower(py_str(or_(e.get("name"), Json(""))));
}
inline bool in_list(const std::vector<std::string>& v, const std::string& s) {
    return std::find(v.begin(), v.end(), s) != v.end();
}

// The categories as top-level entries: a plain one is its own dict; a group is {"group", "name", "children"}.
inline std::vector<Json> group_categories(const std::vector<Json>& cats, const std::vector<std::string>& keep = {},
                                          const std::string& order = "az", const std::vector<std::string>& pinned = {},
                                          const std::string& by = "country") {
    std::vector<Json> special, rest;
    for (const auto& c : cats) (in_list(keep, py_str(c.get("id"))) || is_fav_id(c.get("id")) ? special : rest).push_back(c);
    if (by == "content") {
        std::vector<std::string> codes;
        std::unordered_map<std::string, std::vector<Json>> bucket;
        for (const auto& c : rest) {
            std::string code = content_code(classify(py_str(or_(c.get("name"), Json("")))));
            if (!bucket.count(code)) codes.push_back(code);
            bucket[code].push_back(c);
        }
        struct E {
            std::string code;
            std::string name;
            size_t first;
        };
        std::vector<E> ents;
        for (size_t i = 0; i < codes.size(); i++) ents.push_back({codes[i], group_label(codes[i]), i});
        std::string general = content_code(CONTENT_FALLBACK);
        auto size_of = [&](const E& e) { return bucket[e.code].size(); };
        std::stable_sort(ents.begin(), ents.end(), [&](const E& a, const E& b) {
            bool pa = !in_list(pinned, a.code), pb = !in_list(pinned, b.code);
            if (pa != pb) return pa < pb;
            bool ga = a.code == general, gb = b.code == general;
            if (ga != gb) return ga < gb;
            if (order == "size") {
                if (size_of(a) != size_of(b)) return size_of(a) > size_of(b);
                return fold(a.name) < fold(b.name);
            }
            if (order == "provider") return a.first < b.first;
            return fold(a.name) < fold(b.name);
        });
        std::vector<Json> out = special;
        for (const auto& e : ents) {
            Json g = Json::object();
            g.set("group", e.code);
            g.set("name", e.name);
            Json kids = Json::array();
            for (const auto& k : bucket[e.code]) kids.push(k);
            g.set("children", kids);
            out.push_back(g);
        }
        return out;
    }
    std::vector<std::string> bucket_codes;
    std::unordered_map<std::string, std::vector<Json>> bucket;
    for (const auto& c : rest) {
        auto sc = split_country(py_str(or_(c.get("name"), Json(""))));
        if (!sc.first.empty()) {
            if (!bucket.count(sc.first)) bucket_codes.push_back(sc.first);
            Json d = c;
            d.set("name", sc.second);
            d.set("full", c.get("name"));
            bucket[sc.first].push_back(d);
        }
    }
    std::vector<Json> mixed;
    std::vector<std::string> done;
    for (const auto& c : rest) {
        auto sc = split_country(py_str(or_(c.get("name"), Json(""))));
        if (!sc.first.empty() && bucket[sc.first].size() >= 1) {
            if (in_list(done, sc.first)) continue;
            done.push_back(sc.first);
            Json g = Json::object();
            g.set("group", sc.first);
            g.set("name", group_label(sc.first));
            Json kids = Json::array();
            for (const auto& k : bucket[sc.first]) kids.push(k);
            g.set("children", kids);
            mixed.push_back(g);
        } else
            mixed.push_back(c);
    }
    if (!done.empty()) {
        if (order == "provider") {
            std::stable_sort(mixed.begin(), mixed.end(),
                             [&](const Json& a, const Json& b) {  // pinned groups, the other groups, then what has no country
                                                                  // (4K, ...), each in the provider's order
                                 auto k = [&](const Json& e) {
                                     return !e.has("group") ? 2 : in_list(pinned, e.get("group").str()) ? 0 : 1;
                                 };
                                 return k(a) < k(b);
                             });
        } else {
            std::vector<Json> groups, loose;
            for (const auto& e : mixed) (e.has("group") ? groups : loose).push_back(e);
            std::stable_sort(groups.begin(), groups.end(), [&](const Json& a, const Json& b) {
                bool pa = !in_list(pinned, a.get("group").str()), pb = !in_list(pinned, b.get("group").str());
                if (pa != pb) return pa < pb;
                if (order == "size") {
                    size_t sa = a.get("children").size(), sb = b.get("children").size();
                    if (sa != sb) return sa > sb;
                }
                return lower_name(a) < lower_name(b);
            });
            std::stable_sort(loose.begin(), loose.end(),
                             [](const Json& a, const Json& b) { return lower_name(a) < lower_name(b); });
            mixed = groups;
            mixed.insert(mixed.end(), loose.begin(), loose.end());
        }
    }
    special.insert(special.end(), mixed.begin(), mixed.end());
    return special;
}
inline Json category_row(const std::string& id, const Json& name, bool header, bool open, int indent, size_t count,
                         const std::string& code) {
    Json r = Json::object();
    r.set("id", id);
    r.set("name", name);
    r.set("header", header);
    r.set("open", open);
    r.set("indent", indent);
    r.set("count", static_cast<int64_t>(count));
    r.set("code", code);
    return r;
}
// What the list shows. Only the group *opened* shows its categories.
inline std::vector<Json> category_rows(const std::vector<Json>& cats, const std::string& opened = "", bool grouped = true,
                                       const std::vector<std::string>& keep = {}, const std::string& order = "az",
                                       const std::vector<std::string>& pinned = {}, const std::string& by = "country") {
    std::vector<Json> rows;
    if (!grouped) {
        for (const auto& c : cats) rows.push_back(category_row(py_str(c.get("id")), c.get("name"), false, false, 0, 0, ""));
        return rows;
    }
    for (const auto& e : group_categories(cats, keep, order, pinned, by)) {
        if (!e.has("group")) {
            rows.push_back(category_row(py_str(e.get("id")), e.get("name"), false, false, 0, 0, ""));
            continue;
        }
        std::string g = e.get("group").str();
        bool is_open = g == opened;
        Json h = category_row("group:" + g, e.get("name"), true, is_open, 0, e.get("children").size(), g);
        h.set("pinned", in_list(pinned, g));
        rows.push_back(h);
        if (is_open) {
            std::vector<Json> kids = e.get("children").items();
            if (order != "provider")
                std::stable_sort(kids.begin(), kids.end(), [](const Json& a, const Json& b) {
                    return py_lower(py_str(a.get("name"))) < py_lower(py_str(b.get("name")));
                });
            for (const auto& c : kids) rows.push_back(category_row(py_str(c.get("id")), c.get("name"), false, false, 1, 0, g));
        }
    }
    return rows;
}

// ---- what the provider says about a title ---------------------------------------------------------------------------------
inline std::string trailer_url(const Json& v) {
    std::string t = py_strip(py_str(or_(v, Json(""))));
    if (t.empty()) return "";
    std::string l = lower_ascii(t);
    if (starts_with(l, "http://") || starts_with(l, "https://")) return t;
    auto cps = to_cps(t);
    if (cps.size() < 6 || cps.size() > 20) return "";
    for (char32_t c : cps)
        if (!(is_word_cp(c) || c == '-')) return "";
    return "https://www.youtube.com/watch?v=" + t;
}
inline std::string fmt_duration(const Json& secs) {
    auto f = py_float(secs);
    if (!f || std::isnan(*f) || std::isinf(*f)) return "";
    long long n = static_cast<long long>(*f) / 60;
    if (n <= 0) return "";
    char b[32];
    if (n >= 60)
        std::snprintf(b, sizeof b, "%lldh %02lldm", n / 60, n % 60);
    else
        std::snprintf(b, sizeof b, "%lldm", n);
    return b;
}
inline double num_of(const Json& x) {
    auto f = py_float(x);
    return f ? *f : 0.0;
}
inline std::string upper_ascii(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
inline std::string video_codec_name(const std::string& c) {
    static const std::pair<const char*, const char*> m[] = {{"h264", "H.264"}, {"avc", "H.264"},  {"avc1", "H.264"},
                                                            {"hevc", "H.265"}, {"h265", "H.265"}, {"mpeg4", "MPEG-4"},
                                                            {"vp9", "VP9"},    {"av1", "AV1"}};
    if (const char* r = table_get(m, py_lower(c))) return r;
    return upper_ascii(c);
}
inline std::string audio_codec_name(const std::string& c) {
    static const std::pair<const char*, const char*> m[] = {
        {"eac3", "E-AC3"}, {"ac3", "AC3"}, {"aac", "AAC"}, {"mp3", "MP3"}, {"dts", "DTS"}};
    if (const char* r = table_get(m, py_lower(c))) return r;
    return upper_ascii(c);
}
inline std::string channel_word(long long n) {
    switch (n) {
    case 0: return "";
    case 1: return "mono";
    case 2: return "stereo";
    case 6: return "5.1";
    case 8: return "7.1";
    }
    return std::to_string(n) + " ch";
}
inline std::string bitrate_text(double k) {
    char b[32];
    if (k >= 1000)
        std::snprintf(b, sizeof b, "%.1f Mbps", k / 1000);
    else
        std::snprintf(b, sizeof b, "%d kbps", static_cast<int>(k));
    return b;
}
inline std::string join(const std::vector<std::string>& v, const std::string& sep) {
    std::string o;
    for (size_t i = 0; i < v.size(); i++) o += (i ? sep : "") + v[i];
    return o;
}
inline std::string file_info(const std::string& ext, const Json& info_in) {
    std::vector<std::string> parts;
    if (!ext.empty()) parts.push_back(upper_ascii(ext));
    Json info = info_in.is_object() ? info_in : Json::object();
    Json v = info.get("video");
    if (v.is_object()) {
        long long w = static_cast<long long>(num_of(v.get("width"))), h = static_cast<long long>(num_of(v.get("height")));
        if (h >= 2000 || w >= 3500)
            parts.push_back("4K");
        else if (h >= 1000 || w >= 1800)
            parts.push_back("1080p");
        else if (h >= 680 || w >= 1200)
            parts.push_back("720p");
        else if (h > 0)
            parts.push_back(std::to_string(h) + "p");
        else if (w > 0)
            parts.push_back(std::to_string(w) + " wide");
        std::string c = py_str(or_(v.get("codec_name"), Json("")));
        if (!c.empty()) parts.push_back(video_codec_name(c));
    }
    Json a = info.get("audio");
    if (a.is_object()) {
        std::string c = audio_codec_name(py_str(or_(a.get("codec_name"), Json(""))));
        std::string text = py_strip(c + " " + channel_word(static_cast<long long>(num_of(a.get("channels")))));
        if (!text.empty()) parts.push_back(text);
    }
    double k = num_of(info.get("bitrate"));
    if (k > 0) parts.push_back(bitrate_text(k));
    return join(parts, "   \xE2\x80\xA2   ");
}
inline std::vector<std::string> languages_of(const Json& value) {
    std::vector<std::string> out;
    auto add = [&](const std::string& word) {
        std::string w = py_strip(word);
        std::string lw = py_lower(w);
        if (w.empty() || lw == "und" || lw == "unk" || lw == "none" || lw == "null" || lw == "0" || lw == "n/a") return;
        std::string name;
        if (const char* n = table_get(LANG_NAMES, lw))
            name = n;
        else
            name = cp_len(w) > 3 ? py_title(w) : upper_ascii(w);
        if (!in_list(out, name)) out.push_back(name);
    };
    std::function<void(const Json&)> walk = [&](const Json& v) {
        if (v.is_string()) {
            std::string cur;
            for (char c : v.str()) {
                if (c == ',' || c == '/' || c == ';' || c == '|') {
                    add(cur);
                    cur.clear();
                } else
                    cur += c;
            }
            add(cur);
        } else if (v.is_array()) {
            for (const auto& x : v.items()) walk(x);
        } else if (v.is_object()) {
            Json tags = v.get("tags").is_object() ? v.get("tags") : Json::object();
            for (const char* key : {"language", "lang", "languages"}) {
                if (v.get(key).truthy() || tags.get(key).truthy()) {
                    walk(or_(v.get(key), tags.get(key)));
                    return;
                }
            }
            walk(or_(or_(v.get("title"), v.get("name")), Json("")));
        }
    };
    walk(value);
    return out;
}
// One labelled row each: Container, Resolution, Video, Audio, Bitrate, then the languages where the provider names them.
inline std::vector<Json> file_rows(const std::string& ext, const Json& info_in) {
    Json info = info_in.is_object() ? info_in : Json::object();
    std::vector<Json> rows;
    auto add = [&](const std::string& label, const std::string& value) {
        if (value.empty()) return;
        Json r = Json::object();
        r.set("label", label);
        r.set("value", value);
        rows.push_back(r);
    };
    add("Container", upper_ascii(ext));
    Json v = info.get("video");
    if (v.is_array() && v.size() && v.at(0).is_object()) {
        Json inner = v.at(0);
        v = inner;
    }
    if (v.is_object()) {
        long long w = static_cast<long long>(num_of(v.get("width"))), h = static_cast<long long>(num_of(v.get("height")));
        if (w > 0 && h > 0)
            add("Resolution", std::to_string(w) + "x" + std::to_string(h));
        else if (h > 0)
            add("Resolution", std::to_string(h) + "p");
        add("Video", video_codec_name(py_str(or_(v.get("codec_name"), Json("")))));
    }
    Json a = info.get("audio");
    Json first = (a.is_array() && a.size() && a.at(0).is_object()) ? a.at(0) : a;
    if (first.is_object()) {
        std::string c = audio_codec_name(py_str(or_(first.get("codec_name"), Json(""))));
        add("Audio", py_strip(c + " " + channel_word(static_cast<long long>(num_of(first.get("channels"))))));
    }
    double k = num_of(info.get("bitrate"));
    if (k > 0) add("Bitrate", bitrate_text(k));
    Json langs_in = Json::array();
    langs_in.push((a.is_array() && a.size() > 1) ? a : Json());
    for (const char* key : {"audio_languages", "audio_language", "languages", "audio_tracks"}) langs_in.push(info.get(key));
    add("Audio languages", join(languages_of(langs_in), ", "));
    Json subs = Json::array();
    for (const char* key : {"subtitles", "subtitle", "subtitle_languages", "subtitle_tracks"}) subs.push(info.get(key));
    add("Subtitles", join(languages_of(subs), ", "));
    return rows;
}
inline std::string first_of(const Json& v_in) {
    Json v = v_in;
    if (v.is_array()) {
        Json f;
        for (const auto& x : v.items())
            if (x.truthy()) {
                f = x;
                break;
            }
        v = f.is_null() ? Json("") : f;
    }
    return py_strip(py_str(or_(v, Json(""))));
}
inline std::string clean_rating(const Json& v) {
    std::string r = py_strip(py_str(or_(v, Json(""))));
    auto f = py_float(Json(r));
    if (!f) return "";
    if (*f <= 0) return "";
    char b[32];
    std::snprintf(b, sizeof b, "%.1f", *f);
    return b;
}
inline long long run_secs(const Json& minutes) {
    auto f = py_float(minutes);
    return (f && !std::isnan(*f) && !std::isinf(*f)) ? static_cast<long long>(*f) * 60 : 0;
}
inline std::string added_date(const Json& v) {
    auto f = py_float(v);
    if (!f || std::isnan(*f) || std::isinf(*f)) return "";
    long long n = static_cast<long long>(*f);
    if (n <= 86400) return "";
    return fmt_time(static_cast<std::time_t>(n), "%Y-%m-%d", true);
}
// A film or show row as the list shows it; null where the row is not one.
inline Json vod_row(const Json& r, bool movies) {
    if (!r.is_object()) return Json();
    Json vid = ident_of(r.get(movies ? "stream_id" : "series_id"));
    if (vid.is_null()) return Json();
    std::string rating = py_strip(py_str(or_(r.get("rating"), Json(""))));
    std::string year = cp_prefix(py_str(or_(or_(or_(r.get("year"), r.get("releaseDate")), r.get("release_date")), Json(""))), 4);
    std::vector<std::string> sub;
    if (!year.empty()) sub.push_back(year);
    if (!(rating.empty() || rating == "0" || rating == "0.0")) sub.push_back("\xE2\x98\x85 " + rating);
    Json o = Json::object();
    o.set("id", vid);
    o.set("kind", movies ? "movie" : "series");
    o.set("name", py_strip(py_str(or_(r.get("name"), vid))));
    o.set("icon", art_url(py_str(or_(r.get(movies ? "stream_icon" : "cover"), Json(""))), "w500"));
    o.set("sub", join(sub, "  "));
    o.set("plot", py_str(or_(r.get("plot"), Json(""))));
    o.set("ext", py_str(or_(r.get("container_extension"), Json(""))));
    o.set("rating", clean_rating(r.get("rating")));
    o.set("year", year);
    o.set("cast", py_str(or_(r.get("cast"), Json(""))));
    o.set("director", py_str(or_(r.get("director"), Json(""))));
    o.set("genre", py_str(or_(r.get("genre"), Json(""))));
    o.set("backdrop", first_of(r.get("backdrop_path")));
    o.set("duration", fmt_duration(Json(static_cast<int64_t>(run_secs(r.get("episode_run_time"))))));
    return o;
}

// ---- digits typed on a remote --------------------------------------------------------------------------------------------
class NumberEntry {
public:
    static constexpr size_t MAX_DIGITS = 5;
    std::string text;
    std::string press(const std::string& digit) {
        if (text.size() >= MAX_DIGITS) text.clear();
        text += digit;
        return text;
    }
    std::optional<long long> take() {
        std::string t = text;
        text.clear();
        if (t.empty()) return std::nullopt;
        return std::atoll(t.c_str());
    }
};

}  // namespace arm
