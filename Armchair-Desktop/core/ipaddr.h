// Python's ipaddress, for what the app asks of it: parse an address, and say whether it is private, loopback or link-local.
// The tables are those of Python 3.13 (3.12 and earlier list 192.0.0.0/29 where 3.13 lists 192.0.0.0/24).
#pragma once
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <optional>
#include <string>
#include <vector>

namespace arm {

// ---- ipaddress: what is private, loopback or link-local
// ---------------------------------------------------------------------------
struct Ip {
    bool v6 = false;
    unsigned __int128 n = 0;
};
inline std::optional<unsigned> ip4_parse(const std::string& s) {
    if (s.empty()) return std::nullopt;
    std::vector<std::string> oct;
    size_t a = 0;
    for (;;) {
        size_t d = s.find('.', a);
        oct.push_back(s.substr(a, d == std::string::npos ? std::string::npos : d - a));
        if (d == std::string::npos) break;
        a = d + 1;
    }
    if (oct.size() != 4) return std::nullopt;
    unsigned v = 0;
    for (auto& o : oct) {
        if (o.empty() || o.size() > 3) return std::nullopt;
        for (char c : o)
            if (c < '0' || c > '9') return std::nullopt;
        if (o != "0" && o[0] == '0') return std::nullopt;
        int x = std::atoi(o.c_str());
        if (x > 255) return std::nullopt;
        v = (v << 8) | static_cast<unsigned>(x);
    }
    return v;
}
inline std::optional<unsigned __int128> ip6_parse(const std::string& s) {
    std::vector<std::string> parts;
    size_t a = 0;
    for (;;) {
        size_t c = s.find(':', a);
        parts.push_back(s.substr(a, c == std::string::npos ? std::string::npos : c - a));
        if (c == std::string::npos) break;
        a = c + 1;
    }
    if (parts.size() < 3) return std::nullopt;
    if (parts.back().find('.') != std::string::npos) {
        auto v4 = ip4_parse(parts.back());
        if (!v4) return std::nullopt;
        parts.pop_back();
        char b[16];
        std::snprintf(b, sizeof b, "%x", (*v4 >> 16) & 0xFFFF);
        parts.push_back(b);
        std::snprintf(b, sizeof b, "%x", *v4 & 0xFFFF);
        parts.push_back(b);
    }
    if (parts.size() > 9) return std::nullopt;
    int skip = -1;
    for (size_t i = 1; i + 1 < parts.size(); i++)
        if (parts[i].empty()) {
            if (skip >= 0) return std::nullopt;
            skip = static_cast<int>(i);
        }
    long hi, lo, skipped;
    if (skip >= 0) {
        hi = skip;
        lo = static_cast<long>(parts.size()) - skip - 1;
        if (parts[0].empty()) {
            hi--;
            if (hi) return std::nullopt;
        }
        if (parts.back().empty()) {
            lo--;
            if (lo) return std::nullopt;
        }
        skipped = 8 - (hi + lo);
        if (skipped < 1) return std::nullopt;
    } else {
        if (parts.size() != 8 || parts[0].empty() || parts.back().empty()) return std::nullopt;
        hi = static_cast<long>(parts.size());
        lo = 0;
        skipped = 0;
    }
    auto hextet = [](const std::string& h) -> std::optional<unsigned> {
        if (h.empty() || h.size() > 4) return std::nullopt;
        for (char c : h)
            if (!std::isxdigit(static_cast<unsigned char>(c))) return std::nullopt;
        return static_cast<unsigned>(std::stoul(h, nullptr, 16));
    };
    unsigned __int128 n = 0;
    for (long i = 0; i < hi; i++) {
        auto h = hextet(parts[i]);
        if (!h) return std::nullopt;
        n = (n << 16) | *h;
    }
    n = skipped >= 8 ? 0 : n << (16 * skipped);
    for (long i = static_cast<long>(parts.size()) - lo; i < static_cast<long>(parts.size()); i++) {
        auto h = hextet(parts[i]);
        if (!h) return std::nullopt;
        n = (n << 16) | *h;
    }
    return n;
}
inline std::optional<Ip> ip_parse(const std::string& s) {
    if (auto v = ip4_parse(s)) return Ip{false, *v};
    if (auto v = ip6_parse(s)) return Ip{true, *v};
    return std::nullopt;
}
inline bool in4(unsigned ip, unsigned net, int bits) {
    unsigned mask = bits == 0 ? 0 : ~0u << (32 - bits);
    return (ip & mask) == (net & mask);
}
inline bool in6(unsigned __int128 ip, unsigned __int128 net, int bits) {
    unsigned __int128 mask = bits == 0 ? 0 : (~static_cast<unsigned __int128>(0)) << (128 - bits);
    return (ip & mask) == (net & mask);
}
inline unsigned __int128 v6of(std::initializer_list<unsigned> h) {
    unsigned __int128 n = 0;
    int c = 0;
    for (auto x : h) {
        n = (n << 16) | x;
        c++;
    }
    return n << (16 * (8 - c));
}
inline bool ip_is_private(const Ip& ip) {
    if (!ip.v6) {
        unsigned a = static_cast<unsigned>(ip.n);
        struct N {
            unsigned net;
            int bits;
        };
        static const N priv[] = {{0x00000000u, 8},  {0x0A000000u, 8},  {0x7F000000u, 8},  {0xA9FE0000u, 16}, {0xAC100000u, 12},
                                 {0xC0000000u, 24}, {0xC00000AAu, 31}, {0xC0000200u, 24}, {0xC0A80000u, 16}, {0xC6120000u, 15},
                                 {0xC6336400u, 24}, {0xCB007100u, 24}, {0xF0000000u, 4},  {0xFFFFFFFFu, 32}};
        bool any = false;
        for (auto& n : priv)
            if (in4(a, n.net, n.bits)) any = true;
        return any && a != 0xC0000009u && a != 0xC000000Au;
    }
    if (in6(ip.n, v6of({0, 0, 0, 0, 0, 0xFFFF}), 96)) return ip_is_private(Ip{false, static_cast<unsigned>(ip.n & 0xFFFFFFFFu)});
    struct N6 {
        unsigned __int128 net;
        int bits;
    };
    const N6 priv[] = {{v6of({0, 0, 0, 0, 0, 0, 0, 1}), 128},
                       {0, 128},
                       {v6of({0x64, 0xFF9B, 1}), 48},
                       {v6of({0x100}), 64},
                       {v6of({0x2001}), 23},
                       {v6of({0x2001, 0xDB8}), 32},
                       {v6of({0x2002}), 16},
                       {v6of({0xFC00}), 7},
                       {v6of({0xFE80}), 10}};
    bool any = false;
    for (auto& n : priv)
        if (in6(ip.n, n.net, n.bits)) any = true;
    const N6 ex[] = {{v6of({0x2001, 1, 0, 0, 0, 0, 0, 1}), 128},
                     {v6of({0x2001, 1, 0, 0, 0, 0, 0, 2}), 128},
                     {v6of({0x2001, 3}), 32},
                     {v6of({0x2001, 4, 0x112}), 48},
                     {v6of({0x2001, 0x20}), 28},
                     {v6of({0x2001, 0x30}), 28}};
    for (auto& n : ex)
        if (in6(ip.n, n.net, n.bits)) return false;
    return any;
}
inline bool ip_is_loopback(const Ip& ip) {
    return ip.v6 ? ip.n == 1 : in4(static_cast<unsigned>(ip.n), 0x7F000000u, 8);
}
inline bool ip_is_link_local(const Ip& ip) {
    return ip.v6 ? in6(ip.n, v6of({0xFE80}), 10) : in4(static_cast<unsigned>(ip.n), 0xA9FE0000u, 16);
}

}  // namespace arm
