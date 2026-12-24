// The window icon's colours (appicon.py): which colour fits a theme's accent, and the palette the picture is drawn with. Qt-free;
// qt/app_icon.h draws it.
#pragma once
#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace arm {
namespace appicon {

inline const std::vector<std::pair<std::string, std::string>> COLOURS = {
    {"pink", "#ff5fae"}, {"magenta", "#ee55e8"}, {"red", "#ff4d5e"},   {"orange", "#ff8a2b"}, {"yellow", "#ffcf33"},
    {"lime", "#9be32d"}, {"green", "#1fd98f"},   {"teal", "#12d6c1"},  {"cyan", "#19d3f5"},   {"sky", "#44b8ff"},
    {"blue", "#3d86ff"}, {"violet", "#9a7bff"},  {"silver", "#d5dbe6"}};
inline const std::string* colour_of(const std::string& name) {
    for (const auto& c : COLOURS)
        if (c.first == name) return &c.second;
    return nullptr;
}

struct Rgb {
    double r = 0, g = 0, b = 0;
};
inline bool parse_hex(const std::string& s, Rgb& out) {  // "#rrggbb" or "rrggbb"; false when it is neither
    std::string h = s;
    size_t a = h.find_first_not_of('#');
    h = a == std::string::npos ? "" : h.substr(a);
    if (h.size() != 6) return false;
    int v[3];
    for (int i = 0; i < 3; i++) {
        char* e = nullptr;
        std::string t = h.substr(static_cast<size_t>(i) * 2, 2);
        v[i] = static_cast<int>(std::strtol(t.c_str(), &e, 16));
        if (*e || t.find_first_of("+- \t") != std::string::npos) return false;
    }
    out = {v[0] / 255.0, v[1] / 255.0, v[2] / 255.0};
    return true;
}
inline std::string to_hex(const Rgb& c) {
    char b[16];
    auto q = [](double v) { return std::max(0, std::min(255, static_cast<int>(std::nearbyint(v * 255)))); };
    std::snprintf(b, sizeof b, "#%02x%02x%02x", q(c.r), q(c.g), q(c.b));
    return b;
}
inline std::string mix(const std::string& a, const std::string& b, double t) {  // a, moved t of the way to b
    Rgb x, y;
    parse_hex(a, x);
    parse_hex(b, y);
    return to_hex({x.r + (y.r - x.r) * t, x.g + (y.g - x.g) * t, x.b + (y.b - x.b) * t});
}
// colorsys, as Python writes it
inline void rgb_to_hsv(double r, double g, double b, double& h, double& s, double& v) {
    double maxc = std::max({r, g, b}), minc = std::min({r, g, b});
    v = maxc;
    if (minc == maxc) {
        h = 0;
        s = 0;
        return;
    }
    double d = maxc - minc;
    s = d / maxc;
    double rc = (maxc - r) / d, gc = (maxc - g) / d, bc = (maxc - b) / d;
    h = r == maxc ? bc - gc : g == maxc ? 2.0 + rc - bc : 4.0 + gc - rc;
    h = std::fmod(h / 6.0, 1.0);
    if (h < 0) h += 1.0;
}
inline void rgb_to_hls(double r, double g, double b, double& h, double& l, double& s) {
    double maxc = std::max({r, g, b}), minc = std::min({r, g, b}), sumc = maxc + minc, rangec = maxc - minc;
    l = sumc / 2.0;
    if (minc == maxc) {
        h = 0;
        s = 0;
        return;
    }
    s = l <= 0.5 ? rangec / sumc : rangec / (2.0 - maxc - minc);
    double rc = (maxc - r) / rangec, gc = (maxc - g) / rangec, bc = (maxc - b) / rangec;
    h = r == maxc ? bc - gc : g == maxc ? 2.0 + rc - bc : 4.0 + gc - rc;
    h = std::fmod(h / 6.0, 1.0);
    if (h < 0) h += 1.0;
}
inline double hls_v(double m1, double m2, double hue) {
    hue = std::fmod(hue, 1.0);
    if (hue < 0) hue += 1.0;
    if (hue < 1.0 / 6.0) return m1 + (m2 - m1) * hue * 6.0;
    if (hue < 0.5) return m2;
    if (hue < 2.0 / 3.0) return m1 + (m2 - m1) * (2.0 / 3.0 - hue) * 6.0;
    return m1;
}
inline Rgb hls_to_rgb(double h, double l, double s) {
    if (s == 0.0) return {l, l, l};
    double m2 = l <= 0.5 ? l * (1.0 + s) : l + s - (l * s), m1 = 2.0 * l - m2;
    return {hls_v(m1, m2, h + 1.0 / 3.0), hls_v(m1, m2, h), hls_v(m1, m2, h - 1.0 / 3.0)};
}
// The icon colour for a theme's accent, by hue (greys and whites go to silver).
inline std::string nearest(const std::string& accent) {
    Rgb c;
    if (!parse_hex(accent, c)) return "pink";
    double h, s, v;
    rgb_to_hsv(c.r, c.g, c.b, h, s, v);
    h *= 360;
    if (s < 0.15) return "silver";
    static const std::vector<std::pair<int, const char*>> L = {{12, "red"},    {38, "orange"},  {68, "yellow"},   {105, "lime"},
                                                               {160, "green"}, {185, "teal"},   {195, "cyan"},    {213, "sky"},
                                                               {248, "blue"},  {285, "violet"}, {320, "magenta"}, {345, "pink"}};
    for (const auto& l : L)
        if (h < l.first) return l.second;
    return "red";
}
inline std::string lighter(const std::string& c, double dl) {
    Rgb x;
    parse_hex(c, x);
    double h, l, s;
    rgb_to_hls(x.r, x.g, x.b, h, l, s);
    return to_hex(hls_to_rgb(h, std::max(0.0, std::min(1.0, l + dl)), s));
}
struct Palette {
    std::string accent, hi, bg1, bg2;
};
inline Palette palette(const std::string& name) {
    const std::string* p = colour_of(name);
    std::string a = p ? *p : COLOURS[0].second;
    return {a, lighter(a, 0.17), mix(a, "#05050a", 0.70), mix(a, "#05050a", 0.90)};
}

}  // namespace appicon
}  // namespace arm
