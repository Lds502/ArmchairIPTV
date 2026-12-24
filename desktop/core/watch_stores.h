// The rest of dopeiptv/core/stores.py: the watched cache (Trakt layer + local layer), the watch-later list, the
// followed-series store and episode_rows(). Same text keys, same JSON shape as the Python writes, so what it saved is read
// as it is. Values of the types Python's isinstance(x, int) accepts (a bool counts) are kept as they were stored.
// Whole numbers beyond 64 bits inside the id sets are dropped (Python would keep them).
#pragma once
#include <ctime>
#include <map>
#include <stdexcept>
#include "catalog_logic.h"
#include "stores.h"

namespace arm {

// ---- what Python does with values of any type -------------------------------------------------------------------
inline bool is_pyint(const Json& j) {
    return j.is_bool() || (j.is_int() && !j.is_big());
}

// list(x) / iterating x: a list gives its items, text its characters, an object its keys; anything else raises.
inline std::vector<Json> py_iter(const Json& j) {
    if (j.is_array()) return j.items();
    std::vector<Json> out;
    if (j.is_string()) {
        for (char32_t c : to_cps(j.str())) out.push_back(Json(from_cps({c})));
        return out;
    }
    if (j.is_object()) {
        for (const auto& kv : j.members()) out.push_back(Json(kv.first));
        return out;
    }
    throw std::runtime_error("TypeError: not iterable");
}
// `x or []` then iterate.
inline std::vector<Json> py_iter_or_empty(const Json& j) {
    return j.truthy() ? py_iter(j) : std::vector<Json>{};
}

// <0, 0, >0 like Python's ordering; raises for values that cannot be compared (text with a number ...).
inline int py_cmp(const Json& a, const Json& b) {
    auto num = [](const Json& j) { return j.is_number() || j.is_bool(); };
    if (num(a) && num(b)) {
        double x = a.number(), y = b.number();
        return x < y ? -1 : x > y ? 1 : 0;
    }
    if (a.is_string() && b.is_string()) {
        int c = a.str().compare(b.str());
        return c < 0 ? -1 : c > 0 ? 1 : 0;
    }
    throw std::runtime_error("TypeError: cannot compare");
}
inline void check_hashable(const Json& j) {
    if (j.is_array() || j.is_object()) throw std::runtime_error("TypeError: unhashable");
}
// Distinct (==) elements, the first of each kept.
inline std::vector<Json> py_set(const std::vector<Json>& v) {
    std::vector<Json> out;
    for (const Json& x : v) {
        check_hashable(x);
        bool have = false;
        for (const Json& y : out)
            if (py_eq(x, y)) {
                have = true;
                break;
            }
        if (!have) out.push_back(x);
    }
    return out;
}
inline std::vector<Json> py_sorted(std::vector<Json> v) {
    if (v.size() > 1) {
        for (size_t i = 1; i < v.size(); i++) py_cmp(v[0], v[i]);  // raises for a mix
        std::stable_sort(v.begin(), v.end(), [](const Json& a, const Json& b) { return py_cmp(a, b) < 0; });
    }
    return v;
}
inline Json json_list(const std::vector<Json>& v) {
    Json a = Json::array();
    for (const auto& x : v) a.push(x);
    return a;
}

// ---- sets of ids -------------------------------------------------------------------------------------------------
// A set of ints: ordered by value, each element kept as it was first stored (True stays true).
class IntSet {
public:
    static IntSet read(const Json& value) {
        IntSet s;
        if (!value.is_array()) return s;
        for (const Json& x : value.items())
            if (is_pyint(x)) s.add(x);
        return s;
    }
    void add(const Json& x) { m_.emplace(static_cast<long long>(x.number()), x); }
    void add(long long v) { m_.emplace(v, Json(static_cast<int64_t>(v))); }
    void discard(long long v) { m_.erase(v); }
    bool has(long long v) const { return m_.count(v) > 0; }
    size_t size() const { return m_.size(); }
    bool empty() const { return m_.empty(); }
    void clear() { m_.clear(); }
    Json sorted() const {
        Json a = Json::array();
        for (const auto& kv : m_) a.push(kv.second);
        return a;
    }
    const std::map<long long, Json>& items() const { return m_; }

private:
    std::map<long long, Json> m_;
};

using Pair = std::pair<long long, long long>;
class PairSet {
public:
    void add(const Json& a, const Json& b) {
        Json p = Json::array();
        p.push(a);
        p.push(b);
        m_.emplace(Pair{static_cast<long long>(a.number()), static_cast<long long>(b.number())}, p);
    }
    void add(long long a, long long b) { add(Json(static_cast<int64_t>(a)), Json(static_cast<int64_t>(b))); }
    void discard(Pair k) { m_.erase(k); }
    bool has(Pair k) const { return m_.count(k) > 0; }
    bool empty() const { return m_.empty(); }
    size_t size() const { return m_.size(); }
    Json sorted() const {
        Json a = Json::array();
        for (const auto& kv : m_) a.push(kv.second);
        return a;
    }
    const std::map<Pair, Json>& items() const { return m_; }

private:
    std::map<Pair, Json> m_;
};

// A dict keyed by whole numbers that keeps the order keys were first added in.
template <class V> class OrderedMap {
public:
    V* find(long long k) {
        for (auto& kv : v_)
            if (kv.first == k) return &kv.second;
        return nullptr;
    }
    const V* find(long long k) const {
        for (auto& kv : v_)
            if (kv.first == k) return &kv.second;
        return nullptr;
    }
    V& at_default(long long k) {
        if (V* p = find(k)) return *p;
        v_.emplace_back(k, V());
        return v_.back().second;
    }
    void assign(long long k, V val) {
        if (V* p = find(k))
            *p = std::move(val);
        else
            v_.emplace_back(k, std::move(val));
    }
    void erase(long long k) {
        for (size_t i = 0; i < v_.size(); i++)
            if (v_[i].first == k) {
                v_.erase(v_.begin() + static_cast<long>(i));
                return;
            }
    }
    void clear() { v_.clear(); }
    bool empty() const { return v_.empty(); }
    const std::vector<std::pair<long long, V>>& items() const { return v_; }
    std::vector<std::pair<long long, V>>& items() { return v_; }

private:
    std::vector<std::pair<long long, V>> v_;
};

inline std::string stamp_json(const Json& j) {
    return j.dump(true);
}
inline long long last_sync_of(const Json& v) {
    if (!v.truthy()) return 0;
    auto n = py_int(v);
    return n ? *n : 0;
}
inline std::vector<Json> dict_list(const Json& v) {
    std::vector<Json> out;
    if (v.is_array())
        for (const Json& x : v.items())
            if (x.is_object()) out.push_back(x);
    return out;
}
// Settings value, parsed: nullopt unless it is a JSON object (the stores start empty otherwise).
inline std::optional<Json> read_object(const Settings& s, const std::string& key) {
    std::string raw = s.get(key, "");
    if (raw.empty()) return std::nullopt;
    auto j = Json::parse(raw);
    if (!j || !j->is_object()) return std::nullopt;
    return j;
}
// A snapshot of an item: `name`/`title` fall back on each other, and a field that is missing or null is left out.
inline Json snapshot_of(const Json& item, bool with_kind, const std::string& kind, const Json& tmdb_id) {
    Json snap = Json::object();
    auto put = [&](const char* k, const Json& v) {
        if (!v.is_null()) snap.set(k, v);
    };
    put("name", or_(item.get("name"), item.get("title")));
    put("title", or_(item.get("title"), item.get("name")));
    put("stream_id", item.get("stream_id"));
    put("series_id", item.get("series_id"));
    put("container_extension", item.get("container_extension"));
    put("stream_icon", item.get("stream_icon"));
    put("cover", item.get("cover"));
    put("category_id", item.get("category_id"));
    if (with_kind) put("_kind", Json(kind));
    put("_tmdb_id", tmdb_id);
    return snap;
}
inline Json opt_id(const std::optional<long long>& v) {
    return v ? Json(static_cast<int64_t>(*v)) : Json();
}

// ---- watched ---------------------------------------------------------------------------------------------------------
class WatchedStore {
public:
    explicit WatchedStore(Settings& s) : s_(s) { load(); }

    IntSet trakt_movies, local_movies, local_movie_streams, local_series_streams, local_episode_streams, local_shows,
        synced_shows;
    OrderedMap<PairSet> trakt_episodes, local_episodes;
    std::vector<Json> local_items;
    OrderedMap<std::string> trakt_movie_titles, trakt_show_titles;
    long long last_sync_at = 0;

    static constexpr const char* KEY = "trakt_watched_cache";

    bool movie_in_union(long long id) const { return trakt_movies.has(id) || local_movies.has(id); }
    PairSet episodes_for(long long show) const {
        PairSet out;
        if (const PairSet* a = trakt_episodes.find(show))
            for (auto& kv : a->items()) out.add(kv.second.at(0), kv.second.at(1));
        if (const PairSet* b = local_episodes.find(show))
            for (auto& kv : b->items()) out.add(kv.second.at(0), kv.second.at(1));
        return out;
    }

    // Rebuild the Trakt layer from a sync; the local layer is left alone.
    void replace(const std::vector<long long>& movies, const std::vector<std::pair<long long, std::vector<Pair>>>& shows,
                 const std::optional<std::vector<std::pair<long long, std::string>>>& movie_titles = std::nullopt,
                 const std::optional<std::vector<std::pair<long long, std::string>>>& show_titles = std::nullopt) {
        trakt_movies.clear();
        for (long long m : movies) trakt_movies.add(m);
        trakt_episodes.clear();
        for (const auto& sh : shows) {
            PairSet ps;
            for (const Pair& p : sh.second) ps.add(p.first, p.second);
            trakt_episodes.assign(sh.first, std::move(ps));
        }
        if (movie_titles) {
            trakt_movie_titles.clear();
            for (auto& kv : *movie_titles) trakt_movie_titles.assign(kv.first, kv.second);
        }
        if (show_titles) {
            trakt_show_titles.clear();
            for (auto& kv : *show_titles) trakt_show_titles.assign(kv.first, kv.second);
        }
        last_sync_at = static_cast<long long>(std::time(nullptr));
        save();
    }
    std::optional<std::string> trakt_title(long long id, const std::string& kind) const {
        const auto& src = kind == "series" ? trakt_show_titles : trakt_movie_titles;
        const std::string* p = src.find(id);
        return p ? std::optional<std::string>(*p) : std::nullopt;
    }

    void mark_movie_local(long long id) {
        local_movies.add(id);
        save();
    }
    void unmark_movie(long long id) {
        trakt_movies.discard(id);
        local_movies.discard(id);
        save();
    }
    void mark_episode_local(long long show, long long season, long long episode) {
        local_episodes.at_default(show).add(season, episode);
        save();
    }

    // ([movie ids], [[show, season, episode], ...]) the local marks Trakt does not have yet.
    Json pending_trakt_pushes() const {
        Json movies = Json::array();
        for (auto& kv : local_movies.items())
            if (!trakt_movies.has(kv.first)) movies.push(kv.second);
        Json eps = Json::array();
        for (const auto& se : local_episodes.items()) {
            const PairSet* already = trakt_episodes.find(se.first);
            for (auto& kv : se.second.items()) {
                if (already && already->has(kv.first)) continue;
                Json t = Json::array();
                t.push(Json(static_cast<int64_t>(se.first)));
                t.push(kv.second.at(0));
                t.push(kv.second.at(1));
                eps.push(t);
            }
        }
        Json out = Json::array();
        out.push(movies);
        out.push(eps);
        return out;
    }
    void mark_movie_synced(long long id) {
        local_movies.discard(id);
        trakt_movies.add(id);
        save();
    }
    void mark_episode_synced(long long show, long long season, long long episode) {
        Pair key{season, episode};
        if (PairSet* e = local_episodes.find(show)) {
            if (!e->empty()) {
                e->discard(key);
                if (e->empty()) local_episodes.erase(show);
            }
        }
        trakt_episodes.at_default(show).add(season, episode);
        save();
    }
    void unmark_episode(long long show, long long season, long long episode) {
        Pair key{season, episode};
        for (auto* layer : {&trakt_episodes, &local_episodes}) {
            PairSet* e = layer->find(show);
            if (e && e->has(key)) {
                e->discard(key);
                if (e->empty()) layer->erase(show);
            }
        }
        save();
    }

    bool is_movie_watched(const std::optional<long long>& id) const { return id && movie_in_union(*id); }
    bool is_episode_watched(const std::optional<long long>& show, const std::optional<long long>& season,
                            const std::optional<long long>& episode) const {
        if (!show || !season || !episode) return false;
        return episodes_for(*show).has(Pair{*season, *episode});
    }
    long long show_watched_count(const std::optional<long long>& show) const {
        return show ? static_cast<long long>(episodes_for(*show).size()) : 0;
    }

    void mark_movie_local_by_stream(long long id) {
        local_movie_streams.add(id);
        save();
    }
    void unmark_movie_by_stream(long long id) {
        local_movie_streams.discard(id);
        save();
    }
    bool is_movie_watched_by_stream(const std::optional<long long>& id) const { return id && local_movie_streams.has(*id); }
    void mark_series_local_by_stream(long long id) {
        local_series_streams.add(id);
        save();
    }
    void unmark_series_by_stream(long long id) {
        local_series_streams.discard(id);
        save();
    }
    bool is_series_watched_by_stream(const std::optional<long long>& id) const { return id && local_series_streams.has(*id); }
    void mark_episode_local_by_stream(long long id) {
        local_episode_streams.add(id);
        save();
    }
    void unmark_episode_by_stream(long long id) {
        local_episode_streams.discard(id);
        save();
    }
    bool is_episode_watched_by_stream(const std::optional<long long>& id) const { return id && local_episode_streams.has(*id); }

    void mark_show_local(long long id) {
        local_shows.add(id);
        save();
    }
    void unmark_show(long long id) {
        local_shows.discard(id);
        synced_shows.discard(id);
        save();
    }
    Json pending_show_pushes() const {
        Json a = Json::array();
        for (auto& kv : local_shows.items())
            if (!synced_shows.has(kv.first)) a.push(kv.second);
        return a;
    }
    void mark_show_synced(long long id) {
        local_shows.add(id);
        synced_shows.add(id);
        save();
    }

    // The 'Watched -> Local' list: one snapshot per title, newest first.
    void add_local_item(const Json& item, const std::string& kind, const std::optional<long long>& tmdb_id) {
        Json ident = kind == "vod" ? item.get("stream_id") : item.get("series_id");
        remove_matching(kind, tmdb_id, ident);
        local_items.insert(local_items.begin(), snapshot_of(item, true, kind, opt_id(tmdb_id)));
        save();
    }
    void remove_local_item(const std::string& kind, const std::optional<long long>& tmdb_id, const Json& ident) {
        remove_matching(kind, tmdb_id, ident);
        save();
    }
    std::vector<Json> local_watched_items() const { return local_items; }

    void clear() {
        trakt_movies.clear();
        local_movies.clear();
        trakt_episodes.clear();
        local_episodes.clear();
        local_movie_streams.clear();
        local_series_streams.clear();
        local_episode_streams.clear();
        local_shows.clear();
        synced_shows.clear();
        local_items.clear();
        trakt_movie_titles.clear();
        trakt_show_titles.clear();
        last_sync_at = 0;
        s_.remove(KEY);
    }

    void save() {
        Json p = Json::object();
        p.set("trakt_movies", trakt_movies.sorted());
        p.set("local_movies", local_movies.sorted());
        p.set("trakt_episodes", dump_eps(trakt_episodes));
        p.set("local_episodes", dump_eps(local_episodes));
        p.set("local_movie_streams", local_movie_streams.sorted());
        p.set("local_series_streams", local_series_streams.sorted());
        p.set("local_episode_streams", local_episode_streams.sorted());
        p.set("local_shows", local_shows.sorted());
        p.set("synced_shows", synced_shows.sorted());
        p.set("local_items", json_list(local_items));
        p.set("trakt_movie_titles", dump_titles(trakt_movie_titles));
        p.set("trakt_show_titles", dump_titles(trakt_show_titles));
        p.set("last_sync_at", static_cast<int64_t>(last_sync_at));
        s_.set(KEY, p.dump(true));
    }

private:
    static Json dump_eps(const OrderedMap<PairSet>& m) {
        Json o = Json::object();
        for (auto& kv : m.items()) o.set(std::to_string(kv.first), kv.second.sorted());
        return o;
    }
    static Json dump_titles(const OrderedMap<std::string>& m) {
        Json o = Json::object();
        for (auto& kv : m.items()) o.set(std::to_string(kv.first), Json(kv.second));
        return o;
    }
    static OrderedMap<PairSet> load_eps(const Json& raw) {
        OrderedMap<PairSet> eps;
        if (!raw.is_object()) return eps;
        for (const auto& kv : raw.members()) {
            auto key = py_int(Json(kv.first));
            if (!key) continue;
            if (!kv.second.is_array()) continue;
            PairSet ps;
            for (const Json& p : kv.second.items())
                if (p.is_array() && p.size() == 2 && is_pyint(p.at(0)) && is_pyint(p.at(1))) ps.add(p.at(0), p.at(1));
            eps.assign(*key, std::move(ps));
        }
        return eps;
    }
    static OrderedMap<std::string> load_titles(const Json& raw) {
        OrderedMap<std::string> out;
        if (!raw.is_object()) return out;
        for (const auto& kv : raw.members()) {
            auto key = py_int(Json(kv.first));
            if (!key) continue;
            out.assign(*key, py_str(kv.second));
        }
        return out;
    }
    void load() {
        auto data = read_object(s_, KEY);
        if (!data) return;
        const Json& d = *data;
        // old versions kept a flat "movies"/"episodes" (Trakt only)
        trakt_movies = IntSet::read(d.has("trakt_movies") ? d.get("trakt_movies") : d.get("movies"));
        local_movies = IntSet::read(d.get("local_movies"));
        trakt_episodes = load_eps(or_(d.get("trakt_episodes"), d.get("episodes")));
        local_episodes = load_eps(d.get("local_episodes"));
        local_movie_streams = IntSet::read(d.get("local_movie_streams"));
        local_series_streams = IntSet::read(d.get("local_series_streams"));
        local_episode_streams = IntSet::read(d.get("local_episode_streams"));
        local_shows = IntSet::read(d.get("local_shows"));
        synced_shows = IntSet::read(d.get("synced_shows"));
        local_items = dict_list(d.get("local_items"));
        trakt_movie_titles = load_titles(d.get("trakt_movie_titles"));
        trakt_show_titles = load_titles(d.get("trakt_show_titles"));
        last_sync_at = last_sync_of(d.get("last_sync_at"));
    }
    static bool same_item(const Json& a, const std::string& kind, const std::optional<long long>& tmdb_id, const Json& ident) {
        if (!py_eq(a.get("_kind"), Json(kind))) return false;
        if (tmdb_id && py_eq(a.get("_tmdb_id"), Json(static_cast<int64_t>(*tmdb_id)))) return true;
        const char* field = kind == "vod" ? "stream_id" : "series_id";
        return !ident.is_null() && py_eq(a.get(field), ident);
    }
    void remove_matching(const std::string& kind, const std::optional<long long>& tmdb_id, const Json& ident) {
        std::vector<Json> keep;
        for (const Json& x : local_items)
            if (!same_item(x, kind, tmdb_id, ident)) keep.push_back(x);
        local_items = std::move(keep);
    }
    Settings& s_;
};

// ---- watch later --------------------------------------------------------------------------------------------------------
class WatchlistStore {
public:
    explicit WatchlistStore(Settings& s) : s_(s) {
        auto data = read_object(s_, KEY);
        if (!data) return;
        movies = dict_list(data->get("movies"));
        shows = dict_list(data->get("shows"));
        trakt_movies = IntSet::read(data->get("trakt_movies"));
        trakt_shows = IntSet::read(data->get("trakt_shows"));
        last_sync_at = last_sync_of(data->get("last_sync_at"));
    }
    static constexpr const char* KEY = "trakt_watchlist_cache";
    std::vector<Json> movies, shows;
    IntSet trakt_movies, trakt_shows;
    long long last_sync_at = 0;

    void replace(const std::vector<long long>& m, const std::vector<long long>& sh) {
        trakt_movies.clear();
        for (long long x : m) trakt_movies.add(x);
        trakt_shows.clear();
        for (long long x : sh) trakt_shows.add(x);
        last_sync_at = static_cast<long long>(std::time(nullptr));
        save();
    }
    static bool match(const Json& item, const std::optional<long long>& tmdb_id, const Json& stream_id) {
        if (tmdb_id && py_eq(item.get("_tmdb_id"), Json(static_cast<int64_t>(*tmdb_id)))) return true;
        if (is_pyint(stream_id)) {
            for (const char* key : {"stream_id", "series_id"})
                if (py_eq(item.get(key), stream_id)) return true;
        }
        return false;
    }
    bool has_movie(const std::optional<long long>& tmdb_id, const Json& stream_id = Json()) const {
        return has(trakt_movies, movies, tmdb_id, stream_id);
    }
    bool has_show(const std::optional<long long>& tmdb_id, const Json& stream_id = Json()) const {
        return has(trakt_shows, shows, tmdb_id, stream_id);
    }
    void add_movie_local(const Json& item, const std::optional<long long>& tmdb_id) {
        if (has_movie(tmdb_id, item.get("stream_id"))) return;
        movies.insert(movies.begin(), snapshot_of(item, false, "", opt_id(tmdb_id)));
        save();
    }
    void add_show_local(const Json& item, const std::optional<long long>& tmdb_id) {
        if (has_show(tmdb_id, item.get("series_id"))) return;
        shows.insert(shows.begin(), snapshot_of(item, false, "", opt_id(tmdb_id)));
        save();
    }
    // ([tmdb ids of movies], [tmdb ids of shows]) added here that Trakt does not know yet.
    Json pending_trakt_pushes() const {
        Json out = Json::array();
        out.push(pending(movies, trakt_movies));
        out.push(pending(shows, trakt_shows));
        return out;
    }
    void mark_movie_synced(long long id) {
        trakt_movies.add(id);
        save();
    }
    void mark_show_synced(long long id) {
        trakt_shows.add(id);
        save();
    }
    void remove_movie(const std::optional<long long>& tmdb_id, const Json& stream_id = Json()) {
        if (tmdb_id) trakt_movies.discard(*tmdb_id);
        drop(movies, tmdb_id, stream_id);
        save();
    }
    void remove_show(const std::optional<long long>& tmdb_id, const Json& stream_id = Json()) {
        if (tmdb_id) trakt_shows.discard(*tmdb_id);
        drop(shows, tmdb_id, stream_id);
        save();
    }
    void clear() {
        movies.clear();
        shows.clear();
        trakt_movies.clear();
        trakt_shows.clear();
        last_sync_at = 0;
        s_.remove(KEY);
    }
    void save() {
        Json p = Json::object();
        p.set("movies", json_list(movies));
        p.set("shows", json_list(shows));
        p.set("trakt_movies", trakt_movies.sorted());
        p.set("trakt_shows", trakt_shows.sorted());
        p.set("last_sync_at", static_cast<int64_t>(last_sync_at));
        s_.set(KEY, p.dump(true));
    }

private:
    static bool has(const IntSet& known, const std::vector<Json>& items, const std::optional<long long>& tmdb_id,
                    const Json& stream_id) {
        if (tmdb_id && known.has(*tmdb_id)) return true;
        for (const Json& x : items)
            if (match(x, tmdb_id, stream_id)) return true;
        return false;
    }
    static Json pending(const std::vector<Json>& items, const IntSet& known) {
        IntSet ids;
        for (const Json& m : items) {
            Json t = m.get("_tmdb_id");
            if (is_pyint(t) && !known.has(static_cast<long long>(t.number()))) ids.add(t);
        }
        return ids.sorted();
    }
    static void drop(std::vector<Json>& items, const std::optional<long long>& tmdb_id, const Json& stream_id) {
        std::vector<Json> keep;
        for (const Json& x : items)
            if (!match(x, tmdb_id, stream_id)) keep.push_back(x);
        items = std::move(keep);
    }
    Settings& s_;
};

// ---- followed series ----------------------------------------------------------------------------------------------------
// Every episode in a get_series_info answer, slimmed to what a new episode needs.
inline Json episode_rows(const Json& info) {
    Json out = Json::array();
    Json eps = info.is_object() ? info.get("episodes") : Json();
    std::vector<std::pair<Json, Json>> groups;
    if (eps.is_object()) {
        for (const auto& kv : eps.members()) groups.push_back({Json(kv.first), kv.second});
    } else if (eps.is_array())
        groups.push_back({Json(), eps});
    else
        return out;
    for (const auto& g : groups) {
        for (const Json& ep : py_iter_or_empty(g.second)) {
            if (!ep.is_object()) continue;
            Json id = ep.get("id");
            if (id.is_null() || (id.is_string() && id.str().empty())) continue;
            long long added = 0;
            Json a = ep.get("added");
            if (a.truthy()) {
                auto n = py_int(a);
                added = n ? *n : 0;
            }
            Json row = Json::object();
            row.set("id", py_str(id));
            row.set("season", py_str(or_(or_(ep.get("season"), g.first), Json(""))));
            row.set("episode_num", py_str(or_(ep.get("episode_num"), Json(""))));
            row.set("title", py_str(or_(ep.get("title"), Json(""))));
            row.set("added", static_cast<int64_t>(added));
            out.push(row);
        }
    }
    return out;
}

class FollowedSeriesStore {
public:
    static constexpr size_t MAX_NEW = 50;
    FollowedSeriesStore(Settings& s, const std::string& playlist_id = "")
        : s_(s), key_(playlist_id.empty() ? "followed_series" : "followed_series_" + playlist_id) {
        series_ = Json::object();
        std::string raw = s_.get(key_, "");
        auto data = Json::parse(raw.empty() ? std::string("{}") : raw);
        if (data && data->is_object())
            for (const auto& kv : data->members())
                if (kv.second.is_object() && kv.second.get("snap").is_object()) series_.set(kv.first, kv.second);
    }
    bool is_followed(const Json& id) const { return !id.is_null() && series_.has(py_str(id)); }
    std::vector<std::string> ids() const {
        std::vector<std::string> o;
        for (const auto& kv : series_.members()) o.push_back(kv.first);
        return o;
    }
    Json snapshot(const Json& id) const {
        const Json* e = series_.find(py_str(id));
        Json snap = e ? e->get("snap") : Json();
        return snap.truthy() ? snap : Json::object();
    }
    Json new_ids(const Json& id) const {
        Json out = Json::array();
        const Json* e = series_.find(py_str(id));
        if (!e) return out;
        for (const Json& x : py_iter_or_empty(e->get("new"))) {
            if (!x.is_object()) throw std::runtime_error("AttributeError");
            out.push(x.get("id"));
        }
        return out;
    }
    // Series not asked about within min_age seconds, the longest unasked first.
    std::vector<std::string> due(double now, double min_age) const {
        std::vector<std::pair<long long, std::string>> rows;
        for (const auto& kv : series_.members()) {
            long long checked = int_of(kv.second.get("checked"));
            if (now - static_cast<double>(checked) >= min_age) rows.push_back({checked, kv.first});
        }
        std::sort(rows.begin(), rows.end());
        std::vector<std::string> out;
        for (auto& r : rows) out.push_back(r.second);
        return out;
    }
    void follow(const Json& item) {
        Json sid = item.get("series_id");
        if (sid.is_null() || is_followed(sid)) return;
        Json snap = Json::object();
        for (const char* k : {"series_id", "name", "title", "cover", "stream_icon", "category_id", "_tmdb_id"})
            if (!item.get(k).is_null()) snap.set(k, item.get(k));
        Json e = Json::object();
        e.set("snap", snap);
        e.set("known", Json::array());
        e.set("new", Json::array());
        e.set("primed", false);
        e.set("checked", static_cast<int64_t>(0));
        series_.set(py_str(sid), e);
        save();
    }
    void unfollow(const Json& id) {
        std::string k = py_str(id);
        if (series_.has(k)) {
            series_.erase(k);
            save();
        }
    }
    Json update(const Json& id, const Json& info, std::optional<double> now = std::nullopt) {
        return update_rows(id, episode_rows(info), now);
    }
    // Record what the provider lists now; the episodes that are new since the last look (none on the first).
    Json update_rows(const Json& id, const Json& eps, std::optional<double> now = std::nullopt) {
        Json none = Json::array();
        Json* entry = series_.find(py_str(id));
        if (!entry) return none;
        if (!eps.truthy()) return none;
        double t = now ? *now : static_cast<double>(std::time(nullptr));
        entry->set("checked", static_cast<int64_t>(t));
        std::vector<Json> ids;
        for (const Json& e : py_iter(eps)) {
            if (!e.is_object() || !e.has("id")) throw std::runtime_error("KeyError");
            ids.push_back(e.get("id"));
        }
        ids = py_set(ids);
        if (!entry->get("primed").truthy()) {
            entry->set("known", json_list(py_sorted(ids)));
            entry->set("primed", true);
            save();
            return none;
        }
        std::vector<Json> known = py_set(py_iter_or_empty(entry->get("known")));
        Json fresh = Json::array();
        for (const Json& e : py_iter(eps))
            if (!contains(known, e.get("id"))) fresh.push(e);
        std::vector<Json> merged = known;
        for (const Json& x : ids)
            if (!contains(merged, x)) merged.push_back(x);
        entry->set("known", json_list(py_sorted(merged)));
        if (fresh.size() > 0) {
            std::vector<Json> have;
            std::vector<Json> cur = py_iter_or_empty(entry->get("new"));
            for (const Json& e : cur) {
                if (!e.is_object()) throw std::runtime_error("AttributeError");
                have.push_back(e.get("id"));
            }
            if (entry->get("new").truthy() && !entry->get("new").is_array()) throw std::runtime_error("TypeError");
            std::vector<Json> all = cur;
            for (const Json& e : fresh.items())
                if (!contains(have, e.get("id"))) all.push_back(e);
            if (all.size() > MAX_NEW) all.erase(all.begin(), all.end() - static_cast<long>(MAX_NEW));
            entry->set("new", json_list(all));
        }
        save();
        return fresh;
    }
    // The series was opened: its new episodes are new no longer, and what it lists now is known.
    void seen(const Json& id, const Json& info = Json()) {
        Json* entry = series_.find(py_str(id));
        if (!entry) return;
        if (!info.is_null()) {
            std::vector<Json> ids;
            Json rows = episode_rows(info);
            for (const Json& e : rows.items()) ids.push_back(e.get("id"));
            ids = py_set(ids);
            if (!ids.empty()) {
                std::vector<Json> merged = py_set(py_iter_or_empty(entry->get("known")));
                for (const Json& x : ids)
                    if (!contains(merged, x)) merged.push_back(x);
                entry->set("known", json_list(py_sorted(merged)));
                entry->set("primed", true);
            }
        }
        if (entry->get("new").truthy() || !info.is_null()) {
            entry->set("new", Json::array());
            save();
        }
    }
    // [{snap, new}] for every series with something new, the most recently added first.
    Json with_new() const {
        struct Row {
            Json snap, fresh, key;
        };
        std::vector<Row> rows;
        for (const auto& kv : series_.members()) {
            const Json& e = kv.second;
            if (!e.get("new").truthy()) continue;
            std::vector<Json> news = py_iter(e.get("new"));
            Json best;
            bool first = true;
            for (const Json& x : news) {
                if (!x.is_object()) throw std::runtime_error("AttributeError");
                Json k = or_(x.get("added"), Json(static_cast<int64_t>(0)));
                if (first || py_cmp(k, best) > 0) best = k;
                first = false;
            }
            rows.push_back({e.get("snap"), e.get("new"), best});
        }
        if (rows.size() > 1)
            for (size_t i = 1; i < rows.size(); i++) py_cmp(rows[0].key, rows[i].key);
        std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return py_cmp(a.key, b.key) > 0; });
        Json out = Json::array();
        for (auto& r : rows) {
            Json o = Json::object();
            o.set("snap", r.snap);
            o.set("new", r.fresh);
            out.push(o);
        }
        return out;
    }
    const Json& series() const { return series_; }
    void save() { s_.set(key_, series_.dump(true)); }

private:
    static bool contains(const std::vector<Json>& v, const Json& x) {
        check_hashable(x);
        for (const Json& y : v)
            if (py_eq(x, y)) return true;
        return false;
    }
    static long long int_of(const Json& v) {
        Json t = or_(v, Json(static_cast<int64_t>(0)));
        auto n = py_int(t);
        if (!n) throw std::runtime_error("ValueError");
        return *n;
    }
    Settings& s_;
    std::string key_;
    Json series_;
};

}  // namespace arm
