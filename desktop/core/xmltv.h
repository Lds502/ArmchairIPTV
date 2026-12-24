// The TV guide: reads an XMLTV file and keeps, for each channel, its programmes in time order.
// Only programmes inside the window asked for are kept, and titles and descriptions share one block of text.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "timeutil.h"

namespace arm {

struct Programme {
    int64_t start = 0, stop = 0;
    uint32_t title = 0, desc = 0;  // offsets into the guide's text block
};

class Guide {
public:
    Guide() { pool_.push_back('\0'); }

    // Parses XMLTV text. Programmes that end before keep_from or begin after keep_to are dropped (0 = no limit).
    // Returns how many were kept.
    size_t parse(std::string_view all, int64_t keep_from = 0, int64_t keep_to = 0) {
        by_.clear();
        pool_.assign(1, '\0');
        size_t kept = 0, pos = 0;
        while ((pos = all.find("<programme", pos)) != std::string_view::npos) {
            size_t he = all.find('>', pos);
            if (he == std::string_view::npos) break;
            bool selfclosed = he > pos && all[he - 1] == '/';
            std::string_view head = all.substr(pos, he - pos);
            size_t end = selfclosed ? he : all.find("</programme>", he);
            if (end == std::string_view::npos) break;
            std::string_view body = selfclosed ? std::string_view() : all.substr(he + 1, end - he - 1);
            pos = selfclosed ? he + 1 : end + 12;
            int64_t st = parse_xmltv_time(attr(head, "start"));
            int64_t sp = parse_xmltv_time(attr(head, "stop"));
            std::string_view ch = attr(head, "channel");
            if (ch.empty() || st == 0) continue;
            if (sp == 0) sp = st;
            if ((keep_from && sp < keep_from) || (keep_to && st > keep_to)) continue;
            Programme p;
            p.start = st;
            p.stop = sp;
            p.title = put(inner(body, "title"));
            p.desc = put(inner(body, "desc"));
            by_[std::string(ch)].push_back(p);
            kept++;
        }
        for (auto& kv : by_) {
            std::sort(kv.second.begin(), kv.second.end(),
                      [](const Programme& a, const Programme& b) { return a.start < b.start; });
            kv.second.shrink_to_fit();
        }
        pool_.shrink_to_fit();
        return kept;
    }

    size_t channels() const { return by_.size(); }
    std::string_view text(uint32_t off) const { return std::string_view(pool_.data() + off); }
    size_t bytes() const {
        size_t n = pool_.capacity();
        for (const auto& kv : by_) n += kv.second.capacity() * sizeof(Programme) + kv.first.capacity() + 64;
        return n;
    }
    const std::vector<Programme>* programmes(const std::string& channel) const {
        auto it = by_.find(channel);
        return it == by_.end() ? nullptr : &it->second;
    }

    // What is on at time t, and what follows. Null when the guide has nothing for that moment.
    struct NowNext {
        const Programme* now = nullptr;
        const Programme* next = nullptr;
    };
    NowNext now_next(const std::string& channel, int64_t t) const {
        NowNext r;
        const auto* v = programmes(channel);
        if (!v) return r;
        auto it = std::upper_bound(v->begin(), v->end(), t, [](int64_t x, const Programme& p) { return x < p.start; });
        if (it != v->begin()) {
            const Programme* c = &*(it - 1);
            if (t < c->stop) r.now = c;
        }
        if (it != v->end()) r.next = &*it;
        return r;
    }
    // The last moment the guide covers for a channel (0 when it has none): used to decide when it runs out.
    int64_t last_stop(const std::string& channel) const {
        const auto* v = programmes(channel);
        int64_t m = 0;
        if (v)
            for (const auto& p : *v) m = std::max(m, p.stop);
        return m;
    }

private:
    static std::string_view attr(std::string_view tag, std::string_view name) {
        std::string key = " " + std::string(name) + "=\"";
        size_t p = tag.find(key);
        if (p == std::string_view::npos) return {};
        p += key.size();
        size_t q = tag.find('"', p);
        return q == std::string_view::npos ? std::string_view() : tag.substr(p, q - p);
    }
    static std::string_view inner(std::string_view body, std::string_view tag) {
        std::string open = "<" + std::string(tag);
        size_t p = 0;
        while ((p = body.find(open, p)) != std::string_view::npos) {
            char after = p + open.size() < body.size() ? body[p + open.size()] : '\0';
            if (after == '>' || after == ' ' || after == '/') break;
            p += open.size();
        }
        if (p == std::string_view::npos) return {};
        size_t g = body.find('>', p);
        if (g == std::string_view::npos || body[g - 1] == '/') return {};
        size_t q = body.find("</", g);
        return q == std::string_view::npos ? std::string_view() : body.substr(g + 1, q - g - 1);
    }
    static void put_utf8(std::string& o, unsigned cp) {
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
    // Stores the text with its XML entities decoded; text with none is copied straight.
    uint32_t put(std::string_view s) {
        if (s.empty()) return 0;
        uint32_t off = static_cast<uint32_t>(pool_.size());
        for (size_t i = 0; i < s.size();) {
            if (s[i] == '&') {
                size_t semi = s.find(';', i);
                if (semi != std::string_view::npos && semi - i <= 10) {
                    std::string_view e = s.substr(i + 1, semi - i - 1);
                    if (e == "amp") {
                        pool_ += '&';
                        i = semi + 1;
                        continue;
                    }
                    if (e == "lt") {
                        pool_ += '<';
                        i = semi + 1;
                        continue;
                    }
                    if (e == "gt") {
                        pool_ += '>';
                        i = semi + 1;
                        continue;
                    }
                    if (e == "quot") {
                        pool_ += '"';
                        i = semi + 1;
                        continue;
                    }
                    if (e == "apos") {
                        pool_ += '\'';
                        i = semi + 1;
                        continue;
                    }
                    if (e.size() > 1 && e[0] == '#') {
                        unsigned cp = 0;
                        bool ok = true;
                        if (e[1] == 'x' || e[1] == 'X') {
                            for (size_t k = 2; k < e.size(); k++) {
                                char c = e[k];
                                cp <<= 4;
                                if (c >= '0' && c <= '9')
                                    cp |= static_cast<unsigned>(c - '0');
                                else if (c >= 'a' && c <= 'f')
                                    cp |= static_cast<unsigned>(c - 'a' + 10);
                                else if (c >= 'A' && c <= 'F')
                                    cp |= static_cast<unsigned>(c - 'A' + 10);
                                else
                                    ok = false;
                            }
                        } else {
                            for (size_t k = 1; k < e.size(); k++) {
                                if (e[k] < '0' || e[k] > '9') ok = false;
                                cp = cp * 10 + static_cast<unsigned>(e[k] - '0');
                            }
                        }
                        if (ok && cp) {
                            put_utf8(pool_, cp);
                            i = semi + 1;
                            continue;
                        }
                    }
                }
            }
            pool_ += s[i++];
        }
        pool_.push_back('\0');
        return off;
    }

    std::unordered_map<std::string, std::vector<Programme>> by_;
    std::string pool_;
};

}  // namespace arm
