// The saved user data: favourites, recently played, playlists, parental PIN and per-playlist overrides.
// Ported from dopeiptv/core/stores.py. The data lives in the same text keys (JSON inside QSettings) the Python
// version used, in the same shape, so what it saved is read as it is and what this saves it can read back.
#pragma once
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <vector>
#include "json_value.h"
#include "search.h"  // fold()
#include "settings.h"
#include "sha256.h"

namespace arm {

inline const char* FAV_DEFAULT_GROUP = "all";

// Private viewing: while on, nothing played is kept. Lasts until the program closes.
inline bool& private_viewing() {
    static bool on = false;
    return on;
}

inline std::string random_hex(size_t chars) {
    static std::random_device rd;
    std::string out;
    const char* d = "0123456789abcdef";
    while (out.size() < chars) {
        unsigned v = rd();
        for (int i = 0; i < 8 && out.size() < chars; i++) out += d[(v >> (4 * i)) & 0xF];
    }
    return out;
}
inline std::string trim(std::string s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\n' || s[a] == '\r')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\n' || s[b - 1] == '\r')) b--;
    return s.substr(a, b - a);
}
// The saved text as JSON, or fallback when it is empty or not JSON.
inline Json read_json(const Settings& s, const std::string& key, const Json& fallback) {
    std::string raw = s.get(key, "");
    if (raw.empty()) return fallback;
    auto j = Json::parse(raw);
    return j ? *j : fallback;
}

// Local time as Python's datetime.now().isoformat(): 2026-12-20T10:15:30.123456
inline std::string iso_now() {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    long us = static_cast<long>(std::chrono::duration_cast<std::chrono::microseconds>(now.time_since_epoch()).count() % 1000000);
    std::tm tm{};
    localtime_r(&t, &tm);
    char b[40];
    std::strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%S", &tm);
    if (us == 0) return b;
    char f[48];
    std::snprintf(f, sizeof f, "%s.%06ld", b, us);
    return f;
}
// The Unix time of a local isoformat stamp, or nullopt.
inline std::optional<double> parse_iso_local(const std::string& s) {
    int Y, M, D, h = 0, m = 0, sec = 0;
    if (std::sscanf(s.c_str(), "%d-%d-%dT%d:%d:%d", &Y, &M, &D, &h, &m, &sec) < 3) return std::nullopt;
    std::tm tm{};
    tm.tm_year = Y - 1900;
    tm.tm_mon = M - 1;
    tm.tm_mday = D;
    tm.tm_hour = h;
    tm.tm_min = m;
    tm.tm_sec = sec;
    tm.tm_isdst = -1;
    std::time_t t = std::mktime(&tm);
    if (t == static_cast<std::time_t>(-1)) return std::nullopt;
    double frac = 0;
    size_t dot = s.find('.');
    if (dot != std::string::npos) frac = std::atof(("0" + s.substr(dot)).c_str());
    return static_cast<double>(t) + frac;
}

// ---- favourites -------------------------------------------------------------------------------------------------
class FavoriteStore {
public:
    using Group = std::pair<std::string, std::vector<Json>>;

    FavoriteStore(Settings& s, std::string key = "favorites", std::string id_key = "stream_id")
        : s_(s), key_(std::move(key)), id_key_(std::move(id_key)) {
        Json raw = read_json(s_, key_, Json::object());
        if (!raw.is_object()) raw = Json::object();
        for (const auto& kv : raw.members()) {
            if (!kv.second.is_array()) continue;
            std::vector<Json> rows;
            for (const auto& x : kv.second.items())
                if (x.is_object()) rows.push_back(x);
            groups_.emplace_back(kv.first, std::move(rows));
        }
    }

    const std::vector<Group>& groups() const { return groups_; }
    std::vector<std::string> group_names() const {
        std::vector<std::string> n;
        for (const auto& g : groups_) n.push_back(g.first);
        std::stable_sort(n.begin(), n.end(), [](const std::string& a, const std::string& b) { return fold(a) < fold(b); });
        return n;
    }
    void add(const std::string& group, const Json& item) {
        auto& rows = group_ref(group);
        Json ident = item.get(id_key_);
        if (!any_has(rows, ident)) rows.push_back(item);
        save();
    }
    void remove(const Json& ident, const std::optional<std::string>& group = std::nullopt) {
        for (auto& g : groups_) {
            if (group && g.first != *group) continue;
            drop(g.second, ident);
        }
        save();
    }
    void move(const std::vector<Json>& items, const std::string& target, std::optional<std::string> source = std::nullopt) {
        std::string src = (source && !source->empty()) ? *source : FAV_DEFAULT_GROUP;
        if (src == target) return;
        group_ref(target);
        for (const auto& item : items) {
            Json ident = item.get(id_key_);
            if (ident.is_null()) continue;
            if (auto* sg = find_group(src)) drop(sg->second, ident);
            auto& dest = find_group(target)->second;
            if (!any_has(dest, ident)) dest.push_back(item);
        }
        save();
    }
    void reorder(const std::string& group, const std::vector<Json>& idents) {
        auto* g = find_group(group);
        if (!g || g->second.empty()) return;
        std::vector<Json> unique;  // one row per item
        for (const auto& x : g->second)
            if (!any_has(unique, x.get(id_key_))) unique.push_back(x);
        std::vector<Json> wanted;
        for (const auto& id : idents) {
            if (any_has(wanted, id)) continue;
            for (const auto& x : unique)
                if (x.get(id_key_) == id) {
                    wanted.push_back(x);
                    break;
                }
        }
        size_t next = 0;
        std::vector<Json> out;
        for (const auto& x : unique) {
            if (any_has(wanted, x.get(id_key_)) && next < wanted.size())
                out.push_back(wanted[next++]);
            else
                out.push_back(x);
        }
        g->second = std::move(out);
        save();
    }
    bool is_favorite(const Json& ident) const {
        for (const auto& g : groups_)
            if (any_has(g.second, ident)) return true;
        return false;
    }
    std::vector<std::string> groups_for(const Json& ident) const {
        std::vector<std::string> out;
        for (const auto& g : groups_)
            if (any_has(g.second, ident)) out.push_back(g.first);
        return out;
    }
    void remove_group(const std::string& group) {
        groups_.erase(std::remove_if(groups_.begin(), groups_.end(), [&](const Group& g) { return g.first == group; }),
                      groups_.end());
        if (locked_groups().count(group)) set_group_locked(group, false);
        drop_group_color(group);
        save();
    }
    void ensure_group(const std::string& group) {
        group_ref(group);
        save();
    }
    const std::string& id_key() const { return id_key_; }
    // groups[new] = groups.pop(old): the list moves to the end, nothing else is looked at.
    void rename_raw(const std::string& old_name, const std::string& new_name) {
        auto it = std::find_if(groups_.begin(), groups_.end(), [&](const Group& g) { return g.first == old_name; });
        if (it == groups_.end()) return;
        std::vector<Json> rows = std::move(it->second);
        groups_.erase(it);
        if (auto* g = find_group(new_name))
            g->second = std::move(rows);
        else
            groups_.emplace_back(new_name, std::move(rows));
        save();
    }
    void rename_group(const std::string& old_name, std::string new_name) {
        new_name = trim(new_name);
        if (!find_group(old_name) || new_name.empty() || new_name == old_name) return;
        std::vector<Json> moved = find_group(old_name)->second;
        groups_.erase(std::remove_if(groups_.begin(), groups_.end(), [&](const Group& g) { return g.first == old_name; }),
                      groups_.end());
        auto& dest = group_ref(new_name);
        for (const auto& item : moved)
            if (!any_has(dest, item.get(id_key_))) dest.push_back(item);
        if (is_locked(old_name)) {
            set_group_locked(old_name, false);
            set_group_locked(new_name, true);
        }
        Json colour = group_color(old_name);
        if (colour.truthy()) {
            drop_group_color(old_name);
            if (!group_color(new_name).truthy()) set_group_color(new_name, colour);
        }
        save();
    }
    std::vector<std::string> custom_groups() const {
        std::vector<std::string> out;
        for (auto& g : group_names())
            if (g != FAV_DEFAULT_GROUP) out.push_back(g);
        return out;
    }
    std::set<std::string> locked_groups() const {
        Json j = read_json(s_, key_ + "_locked", Json::array());
        std::set<std::string> out;
        if (j.is_array())
            for (const auto& x : j.items())
                if (x.is_string()) out.insert(x.str());
        return out;
    }
    void set_group_locked(const std::string& group, bool locked) {
        auto cur = locked_groups();
        if (locked)
            cur.insert(group);
        else
            cur.erase(group);
        Json arr = Json::array();
        for (const auto& g : cur) arr.push(g);  // sorted, as Python's sorted()
        s_.set(key_ + "_locked", arr.dump());
    }
    bool is_locked(const std::string& group) const { return locked_groups().count(group) > 0; }
    Json group_color(const std::string& group) const {
        Json d = read_json(s_, key_ + "_colors", Json::object());
        if (!d.is_object()) return Json::object();
        const Json* p = d.find(group);
        return p ? *p : Json::object();
    }
    void set_group_color(const std::string& group, const Json& fields) {
        Json d = read_json(s_, key_ + "_colors", Json::object());
        if (!d.is_object()) d = Json::object();
        Json entry = d.get(group);
        if (!entry.is_object()) entry = Json::object();
        for (const auto& kv : fields.members()) entry.set(kv.first, kv.second);
        bool any = false;
        for (const auto& kv : entry.members())
            if (kv.second.truthy()) any = true;
        if (!any)
            d.erase(group);
        else
            d.set(group, entry);
        s_.set(key_ + "_colors", d.dump());
    }
    std::vector<Json> items(const std::optional<std::string>& group = std::nullopt,
                            const std::set<std::string>& exclude = {}) const {
        if (group && !group->empty()) {
            for (const auto& g : groups_)
                if (g.first == *group) return g.second;
            return {};
        }
        std::vector<Json> out, seen;
        for (const auto& name : group_names()) {
            if (exclude.count(name)) continue;
            for (const auto& g : groups_) {
                if (g.first != name) continue;
                for (const auto& it : g.second) {
                    Json id = it.get(id_key_);
                    if (!any_has(seen, id, false)) {
                        seen.push_back(id);
                        out.push_back(it);
                    }
                }
            }
        }
        return out;
    }

private:
    void save() {
        Json o = Json::object();
        for (const auto& g : groups_) {
            Json a = Json::array();
            for (const auto& r : g.second) a.push(r);
            o.set(g.first, a);
        }
        s_.set(key_, o.dump());
    }
    Group* find_group(const std::string& n) {
        for (auto& g : groups_)
            if (g.first == n) return &g;
        return nullptr;
    }
    std::vector<Json>& group_ref(const std::string& n) {
        if (auto* g = find_group(n)) return g->second;
        groups_.emplace_back(n, std::vector<Json>{});
        return groups_.back().second;
    }
    // by_row: compare a row's id to ident; otherwise compare ids that are already ids
    bool any_has(const std::vector<Json>& rows, const Json& ident, bool by_row = true) const {
        for (const auto& x : rows)
            if ((by_row ? x.get(id_key_) : x) == ident) return true;
        return false;
    }
    void drop(std::vector<Json>& rows, const Json& ident) {
        rows.erase(std::remove_if(rows.begin(), rows.end(), [&](const Json& x) { return x.get(id_key_) == ident; }), rows.end());
    }
    void drop_group_color(const std::string& group) {
        Json d = read_json(s_, key_ + "_colors", Json::object());
        if (d.is_object() && d.erase(group)) s_.set(key_ + "_colors", d.dump());
    }

    Settings& s_;
    std::string key_, id_key_;
    std::vector<Group> groups_;
};

// ---- recently played --------------------------------------------------------------------------------------------
class HistoryStore {
public:
    static constexpr size_t MAX_ENTRIES = 300;

    HistoryStore(Settings& s, std::string key = "history") : s_(s), key_(std::move(key)) {
        Json raw = read_json(s_, key_, Json::array());
        if (raw.is_array())
            for (const auto& e : raw.items())
                if (e.is_object()) entries_.push_back(e);
        bool fixed = false;  // a film played from Favourites was once filed as a channel
        for (auto& e : entries_) {
            if (e.get("_kind") == Json("live")) {
                std::string u = e.get_string("_url");
                if (u.find("/movie/") != std::string::npos) {
                    e.set("_kind", "movie");
                    fixed = true;
                } else if (u.find("/series/") != std::string::npos) {
                    e.set("_kind", "episode");
                    fixed = true;
                }
            }
        }
        if (fixed) save();
    }
    const std::vector<Json>& entries() const { return entries_; }
    std::vector<Json>& entries_mut() { return entries_; }
    const std::string& key() const { return key_; }

    void add(const std::string& url, const Json& title, const Json& icon_url, const Json& key, const std::string& kind,
             const Json& extra = Json()) {
        if (url.empty() || private_viewing()) return;  // private viewing: nothing played is kept
        entries_.erase(std::remove_if(entries_.begin(), entries_.end(), [&](const Json& e) { return same(e, key, kind); }),
                       entries_.end());
        Json entry = Json::object();
        entry.set("name", title);
        entry.set("stream_icon", icon_url);
        entry.set("_url", url);
        entry.set("_key", key);
        entry.set("_kind", kind);
        entry.set("_watched_at", iso_now());
        if (extra.is_object())
            for (const auto& kv : extra.members())
                if (!kv.second.is_null()) entry.set(kv.first, kv.second);
        entries_.insert(entries_.begin(), entry);
        if (entries_.size() > MAX_ENTRIES) entries_.resize(MAX_ENTRIES);
        save();
    }
    void remove(const Json& key, const std::string& kind) {
        entries_.erase(std::remove_if(entries_.begin(), entries_.end(), [&](const Json& e) { return same(e, key, kind); }),
                       entries_.end());
        save();
    }
    void clear() {
        entries_.clear();
        save();
    }
    void clear_kind(const std::set<std::string>& kinds) {
        entries_.erase(
            std::remove_if(entries_.begin(), entries_.end(),
                           [&](const Json& e) { return e.get("_kind").is_string() && kinds.count(e.get("_kind").str()); }),
            entries_.end());
        save();
    }
    std::vector<Json> items() const { return entries_; }
    void save() {
        Json a = Json::array();
        for (size_t i = 0; i < entries_.size() && i < MAX_ENTRIES; i++) a.push(entries_[i]);
        s_.set(key_, a.dump());
    }

private:
    // The same title: the keys written as text are equal (providers mix whole numbers and text) and so are the kinds.
    static std::string as_text(const Json& k) { return k.is_string() ? k.str() : k.is_null() ? "None" : k.dump(); }
    static bool same(const Json& e, const Json& key, const std::string& kind) {
        return as_text(e.get("_key")) == as_text(key) && e.get("_kind") == Json(kind);
    }
    Settings& s_;
    std::string key_;
    std::vector<Json> entries_;
};

// ---- parental PIN -----------------------------------------------------------------------------------------------
class ParentalControl {
public:
    explicit ParentalControl(Settings& s) : s_(s) {}
    bool session_unlocked = false;
    bool has_pin() const { return !s_.get("parental_pin_hash").empty(); }
    void set_pin(const std::string& pin) {
        std::string salt = random_hex(32);
        s_.set("parental_salt", salt);
        s_.set("parental_pin_hash", sha256_hex(salt + pin));
        session_unlocked = false;
    }
    void clear_pin() {
        s_.remove("parental_pin_hash");
        s_.remove("parental_salt");
        session_unlocked = false;
    }
    bool verify(const std::string& pin) const {
        std::string stored = s_.get("parental_pin_hash");
        return !stored.empty() && sha256_hex(s_.get("parental_salt") + pin) == stored;
    }
    void lock_session() { session_unlocked = false; }

private:
    Settings& s_;
};

// ---- per-playlist overrides: categories and channels (hide, rename, lock) ---------------------------------------
class Overrides {
public:
    // category: key "category_overrides"; channel: key "channel_overrides"
    Overrides(Settings& s, std::string key) : s_(s), key_(std::move(key)) {
        data_ = read_json(s_, key_, Json::object());
        if (!data_.is_object()) data_ = Json::object();
    }
    Json get(const std::string& mode, const std::string& id) const {
        const Json* m = data_.find(mode);
        const Json* e = m ? m->find(id) : nullptr;
        return e ? *e : Json::object();
    }
    void update(const std::string& mode, const std::string& id, const Json& fields) {
        Json* m = data_.find(mode);
        if (!m || !m->is_object()) m = &data_.set(mode, Json::object());
        Json* e = m->find(id);
        if (!e || !e->is_object()) e = &m->set(id, Json::object());
        for (const auto& kv : fields.members()) e->set(kv.first, kv.second);
        bool any = false;
        for (const auto& kv : e->members())
            if (kv.second.truthy()) any = true;
        if (!any) m->erase(id);
        save();
    }
    std::string display_name(const std::string& mode, const std::string& id, const std::string& fallback) const {
        std::string n = get(mode, id).get_string("name");
        return n.empty() ? fallback : n;
    }
    bool is_hidden(const std::string& mode, const std::string& id) const { return get(mode, id).get("hidden").truthy(); }
    bool is_locked(const std::string& mode, const std::string& id) const { return get(mode, id).get("locked").truthy(); }
    std::set<std::string> excluded_ids(const std::string& mode, bool include_locked = true) const {
        std::set<std::string> out;
        const Json* m = data_.find(mode);
        if (m && m->is_object())
            for (const auto& kv : m->members())
                if (kv.second.get("hidden").truthy() || (include_locked && kv.second.get("locked").truthy()))
                    out.insert(kv.first);
        return out;
    }
    bool has_overrides(const std::string& mode) const {
        const Json* m = data_.find(mode);
        return m && m->truthy();
    }
    bool anything_hidden() const {
        for (const auto& mk : data_.members())
            if (mk.second.is_object())
                for (const auto& e : mk.second.members())
                    if (e.second.is_object() && e.second.get("hidden").truthy()) return true;
        return false;
    }
    bool anything_renamed(const std::string& mode) const {
        const Json* m = data_.find(mode);
        if (!m || !m->is_object()) return false;
        for (const auto& e : m->members())
            if (e.second.is_object() && e.second.get("name").truthy()) return true;
        return false;
    }
    void reset_mode(const std::string& mode) {
        data_.erase(mode);
        save();
    }

private:
    void save() { s_.set(key_, data_.dump()); }
    Settings& s_;
    std::string key_;
    Json data_;
};

// ---- playlists --------------------------------------------------------------------------------------------------
class PlaylistStore {
public:
    explicit PlaylistStore(Settings& s) : s_(s) {
        Json data = read_json(s_, "playlists", Json::array());
        if (data.is_array())
            for (const auto& p : data.items())
                if (p.is_object()) items_.push_back(p);
        active_id_ = s_.get("active_playlist", "");
        if (items_.empty()) {  // a single account saved by an old version
            std::string server = s_.get("server"), user = s_.get("username"), pw = s_.get("password");
            if (!server.empty() && !user.empty() && !pw.empty()) {
                Json p = Json::object();
                p.set("id", "default");
                p.set("name", "Default");
                p.set("server", server);
                p.set("username", user);
                p.set("password", pw);
                p.set("epg_url", "");
                p.set("refresh", "never");
                items_.push_back(p);
                active_id_ = "default";
                for (const char* legacy : {"favorites", "history"}) {
                    std::string v = s_.get(legacy);
                    if (!v.empty()) s_.set(std::string(legacy) + "_default", v);
                }
                save();
            }
        }
    }
    const std::vector<Json>& playlists() const { return items_; }
    const std::string& active_id() const { return active_id_; }
    const Json* get(const std::string& pid) const {
        for (const auto& p : items_)
            if (p.get_string("id") == pid) return &p;
        return nullptr;
    }
    const Json* active() const {
        if (auto* p = get(active_id_)) return p;
        return items_.empty() ? nullptr : &items_[0];
    }
    Json add(Json playlist) {
        if (!playlist.has("id")) playlist.set("id", random_hex(8));
        items_.push_back(playlist);
        if (active_id_.empty()) active_id_ = playlist.get_string("id");
        save();
        return playlist;
    }
    void update(const std::string& pid, const Json& fields) {
        for (auto& p : items_)
            if (p.get_string("id") == pid) {
                for (const auto& kv : fields.members()) p.set(kv.first, kv.second);
                save();
                return;
            }
    }
    void remove(const std::string& pid) {
        items_.erase(std::remove_if(items_.begin(), items_.end(), [&](const Json& p) { return p.get_string("id") == pid; }),
                     items_.end());
        if (active_id_ == pid) active_id_ = items_.empty() ? "" : items_[0].get_string("id");
        save();
    }
    void set_active(const std::string& pid) {
        if (get(pid)) {
            active_id_ = pid;
            save();
        }
    }
    Json export_data() const {
        Json out = Json::array();
        for (const auto& p : items_) {
            Json row = Json::object();
            for (const char* k : {"name", "kind", "server", "username", "password", "epg_url", "refresh", "mac"})
                row.set(k, p.has(k) ? p.get(k) : Json(""));
            row.set("kind", p.get("kind").truthy() ? p.get("kind") : Json("xtream"));
            row.set("refresh", p.get("refresh").truthy() ? p.get("refresh") : Json("never"));
            if (p.get("options").truthy()) row.set("options", p.get("options"));
            out.push(row);
        }
        return out;
    }
    // How many playlists were new; nullopt when data is not a list at all.
    std::optional<int> import_data(const Json& data) {
        if (!data.is_array()) return std::nullopt;
        int added = 0;
        for (const auto& entry : data.items()) {
            if (!entry.is_object()) continue;
            auto field = [&](const char* k) {
                Json v = entry.get(k);
                return v.is_string() ? trim(v.str()) : std::string();
            };
            std::string kind = field("kind");
            if (kind != "m3u" && kind != "stalker" && kind != "enigma2" && kind != "tvheadend" && kind != "hdhomerun")
                kind = "xtream";
            std::string server = field("server"), user = field("username"), pw = field("password"), mac = field("mac");
            for (auto& c : mac)
                if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);
            if (server.empty() || (kind == "xtream" && !(!user.empty() && !pw.empty())) || (kind == "stalker" && mac.empty()))
                continue;
            bool dup = false;
            for (const auto& p : items_) {
                std::string pk = p.get("kind").truthy() ? p.get_string("kind") : "xtream";
                std::string pm = p.get_string("mac");
                for (auto& c : pm)
                    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);
                if (pk == kind && p.get_string("server") == server && p.get_string("username") == user && pm == mac) {
                    dup = true;
                    break;
                }
            }
            if (dup) continue;
            std::string name = field("name");
            if (name.empty()) {
                size_t sl = server.rfind("//");
                std::string rest = sl == std::string::npos ? server : server.substr(sl + 2);
                name = rest.substr(0, rest.find('/'));
            }
            Json row = Json::object();
            row.set("name", name);
            row.set("kind", kind);
            row.set("server", server);
            row.set("username", user);
            row.set("password", pw);
            row.set("epg_url", field("epg_url"));
            row.set("refresh", field("refresh").empty() ? "never" : field("refresh"));
            if (kind == "stalker") row.set("mac", mac);
            const Json* opt = entry.find("options");
            if (opt && opt->is_object()) {
                Json o = Json::object();
                for (const auto& kv : opt->members())
                    if (kv.second.is_string() || kv.second.is_number() || kv.second.is_bool()) o.set(kv.first, kv.second);
                row.set("options", o);
            }
            add(row);
            added++;
        }
        return added;
    }
    void reorder(const std::vector<std::string>& pids) {
        std::vector<Json> ordered;
        std::set<std::string> named;
        for (const auto& id : pids) {
            if (named.count(id)) continue;
            for (const auto& p : items_)
                if (p.get_string("id") == id) {
                    ordered.push_back(p);
                    named.insert(id);
                    break;
                }
        }
        for (const auto& p : items_)
            if (!named.count(p.get_string("id"))) ordered.push_back(p);
        items_ = std::move(ordered);
        save();
    }

private:
    void save() {
        Json a = Json::array();
        for (const auto& p : items_) a.push(p);
        s_.set("playlists", a.dump());
        s_.set("active_playlist", active_id_);
    }
    Settings& s_;
    std::vector<Json> items_;
    std::string active_id_;
};

}  // namespace arm
