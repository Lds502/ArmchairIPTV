// Python's time.strptime / datetime.strptime for the directives the portals' dates use (%Y %m %d %H %M %S %I %p %B %b), with
// the same rules: the regex alternatives in their order (first match wins, no search for a longer one), whitespace in the format
// matching any run of whitespace, letters case-insensitive, and a date that has to exist.
#pragma once
#include <cctype>
#include <ctime>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace arm {

struct ParsedTime {
    int Y = 1900, m = 1, d = 1, H = 0, M = 0, S = 0;
};

inline long long days_from_civil(long long y, unsigned m, unsigned d) {
    y -= m <= 2;
    const long long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<long long>(doe) - 719468;
}
inline bool valid_date(int Y, int m, int d) {
    static const int md[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (Y < 1 || Y > 9999 || m < 1 || m > 12 || d < 1) return false;
    return d <= md[m - 1] + ((m == 2 && (Y % 4 == 0 && (Y % 100 != 0 || Y % 400 == 0))) ? 1 : 0);
}
// calendar.timegm
inline long long timegm_of(const ParsedTime& t) {
    return days_from_civil(t.Y, t.m, t.d) * 86400LL + t.H * 3600LL + t.M * 60LL + t.S;
}

namespace detail {
struct Vals {
    int Y = 1900, m = 1, d = 1, H = 0, M = 0, S = 0, I = -1, p = -1;
    bool has_I = false;
};
static const char* const MONTHS[] = {"january", "february", "march",     "april",   "may",      "june",
                                     "july",    "august",   "september", "october", "november", "december"};

inline bool dig(const std::string& s, size_t i) {
    return i < s.size() && s[i] >= '0' && s[i] <= '9';
}
inline bool in_range(const std::string& s, size_t i, char lo, char hi) {
    return i < s.size() && s[i] >= lo && s[i] <= hi;
}
// the alternatives of one directive at s[pos], in the order of Python's regex: (length, value)
inline std::vector<std::pair<size_t, int>> alts(char d, const std::string& s, size_t pos) {
    std::vector<std::pair<size_t, int>> o;
    auto two = [&](int v) { return v; };
    auto n2 = [&](size_t i) { return (s[i] - '0') * 10 + (s[i + 1] - '0'); };
    switch (d) {
    case 'Y':
        if (dig(s, pos) && dig(s, pos + 1) && dig(s, pos + 2) && dig(s, pos + 3))
            o.push_back({4, std::atoi(s.substr(pos, 4).c_str())});
        break;
    case 'm':
    case 'I':
        if (s.compare(pos, 1, "1") == 0 && in_range(s, pos + 1, '0', '2')) o.push_back({2, n2(pos)});
        if (s.compare(pos, 1, "0") == 0 && in_range(s, pos + 1, '1', '9')) o.push_back({2, n2(pos)});
        if (in_range(s, pos, '1', '9')) o.push_back({1, s[pos] - '0'});
        break;
    case 'd':
        if (s.compare(pos, 1, "3") == 0 && in_range(s, pos + 1, '0', '1')) o.push_back({2, n2(pos)});
        if (in_range(s, pos, '1', '2') && dig(s, pos + 1)) o.push_back({2, n2(pos)});
        if (s.compare(pos, 1, "0") == 0 && in_range(s, pos + 1, '1', '9')) o.push_back({2, n2(pos)});
        if (in_range(s, pos, '1', '9')) o.push_back({1, s[pos] - '0'});
        if (s.compare(pos, 1, " ") == 0 && in_range(s, pos + 1, '1', '9')) o.push_back({2, s[pos + 1] - '0'});
        break;
    case 'H':
        if (s.compare(pos, 1, "2") == 0 && in_range(s, pos + 1, '0', '3')) o.push_back({2, n2(pos)});
        if (in_range(s, pos, '0', '1') && dig(s, pos + 1)) o.push_back({2, n2(pos)});
        if (dig(s, pos)) o.push_back({1, s[pos] - '0'});
        break;
    case 'M':
        if (in_range(s, pos, '0', '5') && dig(s, pos + 1)) o.push_back({2, n2(pos)});
        if (dig(s, pos)) o.push_back({1, s[pos] - '0'});
        break;
    case 'S':
        if (s.compare(pos, 1, "6") == 0 && in_range(s, pos + 1, '0', '1')) o.push_back({2, n2(pos)});
        if (in_range(s, pos, '0', '5') && dig(s, pos + 1)) o.push_back({2, n2(pos)});
        if (dig(s, pos)) o.push_back({1, s[pos] - '0'});
        break;
    case 'p':
        if (pos + 2 <= s.size()) {
            std::string t = s.substr(pos, 2);
            for (auto& c : t) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (t == "am")
                o.push_back({2, 0});
            else if (t == "pm")
                o.push_back({2, 1});
        }
        break;
    case 'B':
    case 'b':
        for (int i = 0; i < 12; i++) {
            std::string name = MONTHS[i];
            if (d == 'b') name = name.substr(0, 3);
            if (pos + name.size() <= s.size()) {
                bool same = true;
                for (size_t k = 0; k < name.size(); k++)
                    if (std::tolower(static_cast<unsigned char>(s[pos + k])) != name[k]) same = false;
                if (same) o.push_back({name.size(), i + 1});
            }
        }
        break;
    default: break;
    }
    (void)two;
    return o;
}
inline bool is_ws(unsigned char c) {
    return c == ' ' || (c >= 9 && c <= 13) || (c >= 0x1C && c <= 0x1F);
}
inline bool run(const std::string& f, size_t fi, const std::string& s, size_t pos, Vals& v, size_t& end) {
    if (fi >= f.size()) {
        end = pos;
        return true;
    }
    char c = f[fi];
    if (c == '%' && fi + 1 < f.size()) {
        char d = f[fi + 1];
        for (auto& a : alts(d, s, pos)) {
            Vals keep = v;
            switch (d) {
            case 'Y': v.Y = a.second; break;
            case 'm':
            case 'B':
            case 'b': v.m = a.second; break;
            case 'd': v.d = a.second; break;
            case 'H': v.H = a.second; break;
            case 'M': v.M = a.second; break;
            case 'S': v.S = a.second; break;
            case 'I':
                v.I = a.second;
                v.has_I = true;
                break;
            case 'p': v.p = a.second; break;
            }
            if (run(f, fi + 2, s, pos + a.first, v, end)) return true;
            v = keep;
        }
        return false;
    }
    if (is_ws(static_cast<unsigned char>(c))) {
        size_t fj = fi;
        while (fj < f.size() && is_ws(static_cast<unsigned char>(f[fj]))) fj++;
        size_t n = 0;
        while (pos + n < s.size() && is_ws(static_cast<unsigned char>(s[pos + n]))) n++;
        for (size_t k = n; k >= 1; k--)
            if (run(f, fj, s, pos + k, v, end)) return true;
        return false;
    }
    if (pos < s.size() && std::tolower(static_cast<unsigned char>(s[pos])) == std::tolower(static_cast<unsigned char>(c)))
        return run(f, fi + 1, s, pos + 1, v, end);
    return false;
}
}  // namespace detail

// nullopt where Python raises ValueError. *datetime_rules*: seconds above 59 are refused (datetime.strptime), else allowed up
// to 61.
inline std::optional<ParsedTime> py_strptime(const std::string& text, const std::string& format, bool datetime_rules) {
    detail::Vals v;
    size_t end = 0;
    if (!detail::run(format, 0, text, 0, v, end) || end != text.size()) return std::nullopt;
    if (v.has_I) {
        if (v.p <= 0) {
            v.H = v.I == 12 ? 0 : v.I;
        } else
            v.H = v.I != 12 ? v.I + 12 : v.I;
    }
    if (!valid_date(v.Y, v.m, v.d)) return std::nullopt;
    if (datetime_rules && v.S > 59) return std::nullopt;
    ParsedTime t;
    t.Y = v.Y;
    t.m = v.m;
    t.d = v.d;
    t.H = v.H;
    t.M = v.M;
    t.S = v.S;
    return t;
}

}  // namespace arm
