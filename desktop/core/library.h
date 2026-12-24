// library.py: where you left off. ResumeStore (url + position), ContinueList (rows to carry on with), ShowState (the episode
// watched last per show, and which episodes were seen), and the small helpers clock() and next_episode(). Same keys and JSON
// shapes as the Python, so what it saved is read as it is. The caller gives the time (so tests can fix it).
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>
#include "catalog_logic.h"
#include "settings.h"

namespace arm {
namespace lib {

inline std::string clock(double seconds) {
    long long s = seconds > 0 ? static_cast<long long>(seconds) : 0;
    long long h = s / 3600, m = s % 3600 / 60, sec = s % 60;
    char b[40];
    if (h)
        std::snprintf(b, sizeof b, "%lld:%02lld:%02lld", h, m, sec);
    else
        std::snprintf(b, sizeof b, "%lld:%02lld", m, sec);
    return b;
}
inline double round1(double x) {
    char b[64];
    std::snprintf(b, sizeof b, "%.1f", x);
    return std::strtod(b, nullptr);
}

// The episode after `ep_id` in `eps` (as listed), or null at the end or when it is not there.
inline Json next_episode(const std::vector<Json>& eps, const std::string& ep_id) {
    for (size_t i = 0; i < eps.size(); i++)
        if (py_str(eps[i].get("id")) == ep_id) return i + 1 < eps.size() ? eps[i + 1] : Json();
    return Json();
}

inline Json read_list(const Settings& s, const std::string& key, bool need_url) {
    Json out = Json::array();
    auto text = s.get(key, "");
    auto d = Json::parse(text.empty() ? "[]" : text);
    if (!d || !d->is_array()) return out;
    for (const auto& e : d->items()) {
        if (!e.is_object()) continue;
        Json k = e.get(need_url ? "url" : "id");
        if (!k.truthy()) continue;
        out.push(e);
    }
    return out;
}

class ResumeStore {
public:
    static constexpr size_t MAX = 60;
    static constexpr double MIN_POS = 30.0, END_LEFT = 45.0, END_FRACTION = 0.95;
    std::function<bool()> priv = [] { return false; };

    ResumeStore(Settings& s, std::string key = "armchair/resume")
        : s_(s), key_(std::move(key)), entries_(read_list(s, key_, true)) {}

    bool update(const std::string& url, const std::string& title, const std::string& kind, double pos, double dur, double now) {
        if (url.empty() || priv()) return false;
        bool finished = dur > 0 && (pos >= dur * END_FRACTION || dur - pos < END_LEFT);
        if (finished) return remove(url);
        if (pos < MIN_POS) return false;
        Json keep = Json::array();
        for (const auto& e : entries_.items())
            if (py_str(e.get("url")) != url) keep.push(e);
        Json row = Json::object();
        row.set("url", Json(url));
        row.set("title", Json(title));
        row.set("kind", Json(kind));
        row.set("pos", Json(round1(pos)));
        row.set("dur", Json(round1(dur)));
        row.set("at", Json(now));
        Json all = Json::array();
        all.push(row);
        for (const auto& e : keep.items()) all.push(e);
        entries_ = cut(all);
        save();
        return true;
    }
    // The entry for url, or null.
    Json get(const std::string& url) const {
        for (const auto& e : entries_.items())
            if (e.get("url").is_string() ? e.get("url").str() == url : false) return e;
        return Json();
    }
    bool remove(const std::string& url) {
        Json keep = Json::array();
        for (const auto& e : entries_.items())
            if (!(e.get("url").is_string() && e.get("url").str() == url)) keep.push(e);
        if (keep.size() == entries_.size()) return false;
        entries_ = keep;
        save();
        return true;
    }
    std::vector<Json> items() const { return entries_.items(); }
    int clear(long long seconds, double now) {
        size_t before = entries_.size();
        double c = now - static_cast<double>(seconds);
        Json keep = Json::array();
        if (seconds > 0)
            for (const auto& e : entries_.items()) {
                double at = num_of(or_(e.get("at"), Json(now)));
                if (at == 0) at = now;
                if (at < c) keep.push(e);
            }
        entries_ = keep;
        if (entries_.size() != before) save();
        return static_cast<int>(before - entries_.size());
    }

private:
    Settings& s_;
    std::string key_;
    Json entries_;
    static Json cut(const Json& a) {
        Json o = Json::array();
        for (size_t i = 0; i < a.size() && i < MAX; i++) o.push(a.at(i));
        return o;
    }
    void save() { s_.set(key_, cut(entries_).dump()); }
};

class ContinueList {
public:
    static constexpr size_t MAX = 40;
    std::function<bool()> priv = [] { return false; };
    ContinueList(Settings& s, const std::string& kind)
        : s_(s), key_("armchair/continue_" + kind), rows_(read_list(s, key_, false)) {}

    void add(const Json& row, double now) {
        if (priv() || !row.get("id").truthy()) return;
        if (rows_.size() && py_eq(rows_.at(0).get("id"), row.get("id"))) {
            Json first = rows_.at(0);
            if (now - num_of(or_(first.get("_at"), Json(0))) > 60) {
                first.set("_at", Json(now));
                Json all = Json::array();
                all.push(first);
                for (size_t i = 1; i < rows_.size(); i++) all.push(rows_.at(i));
                rows_ = all;
                save();
            }
            return;
        }
        Json all = Json::array();
        Json r = row;
        r.set("_at", Json(now));
        all.push(r);
        for (const auto& e : rows_.items())
            if (!py_eq(e.get("id"), row.get("id"))) all.push(e);
        rows_ = all;
        save();
    }
    void remove(const Json& ident) {
        Json keep = Json::array();
        for (const auto& r : rows_.items())
            if (!py_eq(r.get("id"), ident)) keep.push(r);
        if (keep.size() != rows_.size()) {
            rows_ = keep;
            save();
        }
    }
    std::vector<Json> items() const { return rows_.items(); }
    int clear(long long seconds, double now) {
        size_t before = rows_.size();
        double c = now - static_cast<double>(seconds);
        Json keep = Json::array();
        if (seconds > 0)
            for (const auto& r : rows_.items()) {
                double at = num_of(or_(r.get("_at"), Json(now)));
                if (at == 0) at = now;
                if (at < c) keep.push(r);
            }
        rows_ = keep;
        if (rows_.size() != before) save();
        return static_cast<int>(before - rows_.size());
    }

private:
    Settings& s_;
    std::string key_;
    Json rows_;
    void save() {
        Json o = Json::array();
        for (size_t i = 0; i < rows_.size() && i < MAX; i++) o.push(rows_.at(i));
        s_.set(key_, o.dump());
    }
};

class ShowState {
public:
    static constexpr size_t MAX_LAST = 300, MAX_SEEN = 3000;
    std::function<bool()> priv = [] { return false; };
    explicit ShowState(Settings& s) : s_(s) {
        last_ = Json::object();
        seen_ = Json::object();
        auto text = s.get(KEY, "");
        auto d = Json::parse(text.empty() ? "{}" : text);
        if (d && d->is_object()) {
            const Json l = d->get("last"), n = d->get("seen");
            if (l.is_object()) last_ = l;
            if (n.is_object()) seen_ = n;
        }
    }
    void note_last(const std::string& show, const std::string& ep, double now) {
        if (priv() || show.empty() || ep.empty()) return;
        const Json cur = last_.get(show);
        if (cur.truthy() && cur.is_array() && cur.size() >= 1 && py_str(cur.at(0)) == ep &&
            now - num_of(cur.size() > 1 ? cur.at(1) : Json(0)) < 300)
            return;
        Json pair = Json::array();
        pair.push(Json(ep));
        pair.push(Json(now));
        last_.set(show, pair);
        save();
    }
    std::string last_episode(const std::string& show) const {
        const Json cur = last_.get(show);
        return cur.truthy() && cur.is_array() && cur.size() ? py_str(cur.at(0)) : std::string();
    }
    bool has_last(const std::string& show) const {
        const Json cur = last_.get(show);
        return cur.truthy() && cur.is_array() && cur.size();
    }
    void mark_seen(const std::string& ep, double now) {
        if (priv() || ep.empty() || seen_.find(ep)) return;
        seen_.set(ep, Json(now));
        save();
    }
    bool is_seen(const std::string& ep) const { return seen_.find(ep) != nullptr; }
    int clear(long long seconds, double now) {
        double c = now - static_cast<double>(seconds);
        size_t before = last_.size() + seen_.size();
        if (seconds <= 0) {
            last_ = Json::object();
            seen_ = Json::object();
        } else {
            Json l = Json::object(), n = Json::object();
            const Json lc = last_, sc = seen_;
            for (const auto& kv : lc.members()) {
                double at = num_of(kv.second.is_array() && kv.second.size() > 1 ? kv.second.at(1) : Json(0));
                if (at == 0) at = now;
                if (at < c) l.set(kv.first, kv.second);
            }
            for (const auto& kv : sc.members()) {
                double at = num_of(kv.second);
                if (at == 0) at = now;
                if (at < c) n.set(kv.first, kv.second);
            }
            last_ = l;
            seen_ = n;
        }
        size_t gone = before - last_.size() - seen_.size();
        if (gone) save();
        return static_cast<int>(gone);
    }
    Json last_json() const { return last_; }

private:
    static constexpr const char* KEY = "armchair/showstate";
    Settings& s_;
    Json last_, seen_;
    static double at_of(const Json& v) { return num_of(v.is_array() ? (v.size() > 1 ? v.at(1) : Json(0)) : v); }
    static void trim(Json& d, size_t cap) {
        if (d.size() <= cap) return;
        std::vector<std::pair<std::string, double>> ks;
        const Json c = d;
        for (const auto& kv : c.members()) ks.emplace_back(kv.first, at_of(kv.second));
        std::stable_sort(ks.begin(), ks.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
        for (size_t i = 0; i < ks.size() - cap; i++) d.erase(ks[i].first);
    }
    void save() {
        trim(last_, MAX_LAST);
        trim(seen_, MAX_SEEN);
        Json o = Json::object();
        o.set("last", last_);
        o.set("seen", seen_);
        s_.set(KEY, o.dump());
    }
};

}  // namespace lib
}  // namespace arm
