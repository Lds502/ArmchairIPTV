// Time helpers with no dependence on the C library's time zone state.
#pragma once
#include <cstdint>
#include <string_view>

namespace arm {

// Days since 1970-01-01 for a civil date (proleptic Gregorian).
inline int64_t days_from_civil(int y, unsigned m, unsigned d) {
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return static_cast<int64_t>(era) * 146097 + static_cast<int64_t>(doe) - 719468;
}

// "20261220103000 +0100" -> Unix seconds (UTC). The offset is optional. 0 for text that is not a time.
inline int64_t parse_xmltv_time(std::string_view s) {
    if (s.size() < 14) return 0;
    for (int i = 0; i < 14; i++)
        if (s[i] < '0' || s[i] > '9') return 0;
    auto n = [&](size_t i, size_t k) {
        int v = 0;
        for (size_t j = 0; j < k; j++) v = v * 10 + (s[i + j] - '0');
        return v;
    };
    int64_t t = days_from_civil(n(0, 4), static_cast<unsigned>(n(4, 2)), static_cast<unsigned>(n(6, 2))) * 86400 +
                n(8, 2) * 3600 + n(10, 2) * 60 + n(12, 2);
    size_t p = s.find_first_of("+-", 14);
    if (p != std::string_view::npos && s.size() >= p + 5) {
        bool ok = true;
        for (size_t i = 1; i <= 4; i++)
            if (s[p + i] < '0' || s[p + i] > '9') ok = false;
        if (ok) {
            int off = (s[p + 1] - '0') * 36000 + (s[p + 2] - '0') * 3600 + (s[p + 3] - '0') * 600 + (s[p + 4] - '0') * 60;
            t -= (s[p] == '-') ? -off : off;
        }
    }
    return t;
}

}  // namespace arm
