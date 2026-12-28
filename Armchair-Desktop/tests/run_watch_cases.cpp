// Runs the scenarios of make_watch_cases.py through the C++ watched / watch-later / followed-series stores.
#include <fstream>
#include <memory>
#include <sstream>
#include "../core/watch_stores.h"
using namespace arm;

static std::optional<long long> oi(const Json& j) { if (j.is_null()) return std::nullopt; return static_cast<long long>(j.number()); }
static long long ll(const Json& j) { return static_cast<long long>(j.number()); }
static Json norm_state(const MemorySettings& m) {
    Json o = Json::object();
    for (const char* k : {"trakt_watched_cache", "trakt_watchlist_cache", "followed_series", "followed_series_p1"}) {
        auto it = m.m_.find(k);
        if (it == m.m_.end()) continue;
        auto j = Json::parse(it->second);
        if (!j) { o.set(k, it->second); continue; }
        if (j->is_object() && j->get("last_sync_at").is_number() && j->get("last_sync_at").number() > 1000000000) j->set("last_sync_at", static_cast<int64_t>(1));
        o.set(k, *j);
    }
    return o;
}
static Json plain(const std::vector<Json>& v) { Json a = Json::array(); for (auto& x : v) a.push(x); return a; }
static Json strs(const std::vector<std::string>& v) { Json a = Json::array(); for (auto& x : v) a.push(Json(x)); return a; }

static Json run_watched(WatchedStore& w, const std::string& m, const std::vector<Json>& a) {
    if (m == "mark_movie_local") w.mark_movie_local(ll(a[0]));
    else if (m == "unmark_movie") w.unmark_movie(ll(a[0]));
    else if (m == "mark_episode_local") w.mark_episode_local(ll(a[0]), ll(a[1]), ll(a[2]));
    else if (m == "pending_trakt_pushes") return w.pending_trakt_pushes();
    else if (m == "mark_movie_synced") w.mark_movie_synced(ll(a[0]));
    else if (m == "mark_episode_synced") w.mark_episode_synced(ll(a[0]), ll(a[1]), ll(a[2]));
    else if (m == "unmark_episode") w.unmark_episode(ll(a[0]), ll(a[1]), ll(a[2]));
    else if (m == "is_movie_watched") return Json(w.is_movie_watched(oi(a[0])));
    else if (m == "is_episode_watched") return Json(w.is_episode_watched(oi(a[0]), oi(a[1]), oi(a[2])));
    else if (m == "show_watched_count") return Json(static_cast<int64_t>(w.show_watched_count(oi(a[0]))));
    else if (m == "mark_movie_local_by_stream") w.mark_movie_local_by_stream(ll(a[0]));
    else if (m == "unmark_movie_by_stream") w.unmark_movie_by_stream(ll(a[0]));
    else if (m == "is_movie_watched_by_stream") return Json(w.is_movie_watched_by_stream(oi(a[0])));
    else if (m == "mark_series_local_by_stream") w.mark_series_local_by_stream(ll(a[0]));
    else if (m == "unmark_series_by_stream") w.unmark_series_by_stream(ll(a[0]));
    else if (m == "is_series_watched_by_stream") return Json(w.is_series_watched_by_stream(oi(a[0])));
    else if (m == "mark_episode_local_by_stream") w.mark_episode_local_by_stream(ll(a[0]));
    else if (m == "unmark_episode_by_stream") w.unmark_episode_by_stream(ll(a[0]));
    else if (m == "is_episode_watched_by_stream") return Json(w.is_episode_watched_by_stream(oi(a[0])));
    else if (m == "mark_show_local") w.mark_show_local(ll(a[0]));
    else if (m == "unmark_show") w.unmark_show(ll(a[0]));
    else if (m == "pending_show_pushes") return w.pending_show_pushes();
    else if (m == "mark_show_synced") w.mark_show_synced(ll(a[0]));
    else if (m == "add_local_item") w.add_local_item(a[0], a[1].str(), oi(a[2]));
    else if (m == "remove_local_item") w.remove_local_item(a[0].str(), oi(a[1]), a[2]);
    else if (m == "local_watched_items") return plain(w.local_watched_items());
    else if (m == "episodes_for") return w.episodes_for(ll(a[0])).sorted();
    else if (m == "trakt_title") { auto t = w.trakt_title(ll(a[0]), a[1].str()); return t ? Json(*t) : Json(); }
    else if (m == "clear") w.clear();
    else if (m == "replace") {
        std::vector<long long> movies; for (auto& x : a[0].items()) movies.push_back(ll(x));
        std::vector<std::pair<long long, std::vector<Pair>>> shows;
        for (auto& sh : a[1].items()) { std::vector<Pair> ps; for (auto& p : sh.at(1).items()) ps.push_back({ll(p.at(0)), ll(p.at(1))}); shows.push_back({ll(sh.at(0)), ps}); }
        auto titles = [](const Json& j) { std::optional<std::vector<std::pair<long long, std::string>>> o; if (!j.is_null()) { o.emplace(); for (auto& kv : j.items()) o->push_back({static_cast<long long>(kv.at(0).number()), kv.at(1).str()}); } return o; };
        w.replace(movies, shows, titles(a[2]), titles(a[3]));
    } else throw std::runtime_error("unknown " + m);
    return Json();
}
static Json run_watchlist(WatchlistStore& w, const std::string& m, const std::vector<Json>& a) {
    if (m == "replace") { std::vector<long long> x, y; for (auto& v : a[0].items()) x.push_back(ll(v)); for (auto& v : a[1].items()) y.push_back(ll(v)); w.replace(x, y); }
    else if (m == "has_movie") return Json(w.has_movie(oi(a[0]), a[1]));
    else if (m == "has_show") return Json(w.has_show(oi(a[0]), a[1]));
    else if (m == "add_movie_local") w.add_movie_local(a[0], oi(a[1]));
    else if (m == "add_show_local") w.add_show_local(a[0], oi(a[1]));
    else if (m == "pending_trakt_pushes") return w.pending_trakt_pushes();
    else if (m == "mark_movie_synced") w.mark_movie_synced(ll(a[0]));
    else if (m == "mark_show_synced") w.mark_show_synced(ll(a[0]));
    else if (m == "remove_movie") w.remove_movie(oi(a[0]), a[1]);
    else if (m == "remove_show") w.remove_show(oi(a[0]), a[1]);
    else if (m == "clear") w.clear();
    else throw std::runtime_error("unknown " + m);
    return Json();
}
static Json run_followed(FollowedSeriesStore& f, const std::string& m, const std::vector<Json>& a) {
    if (m == "follow") f.follow(a[0]);
    else if (m == "unfollow") f.unfollow(a[0]);
    else if (m == "is_followed") return Json(f.is_followed(a[0]));
    else if (m == "ids") return strs(f.ids());
    else if (m == "snapshot") return f.snapshot(a[0]);
    else if (m == "new_ids") return f.new_ids(a[0]);
    else if (m == "due") return strs(f.due(a[0].number(), a[1].number()));
    else if (m == "update") return f.update(a[0], a[1], a[2].number());
    else if (m == "update_rows") return f.update_rows(a[0], a[1], a[2].number());
    else if (m == "seen") f.seen(a[0], a.size() > 1 ? a[1] : Json());
    else if (m == "with_new") return f.with_new();
    else throw std::runtime_error("unknown " + m);
    return Json();
}
int main(int, char** argv) {
    std::ifstream f(argv[1]);
    std::stringstream ss; ss << f.rdbuf();
    auto cases = Json::parse(ss.str());
    Json out = Json::array();
    for (const auto& c : cases->items()) {
        Json res = Json::array();
        std::string kind = c.get("s").str();
        if (kind == "rows") {
            Json o = Json::object();
            try { o.set("ok", episode_rows(c.get("ops").at(0).at(1))); } catch (const std::exception&) { o.set("err", "x"); }
            res.push(o); out.push(res); continue;
        }
        MemorySettings mem;
        Json init = c.get("init");
        std::string pl = c.get("pl").is_string() ? c.get("pl").str() : "";
        if (init.is_string()) mem.set(kind == "watched" ? "trakt_watched_cache" : kind == "watchlist" ? "trakt_watchlist_cache" : (pl.empty() ? "followed_series" : "followed_series_p1"), init.str());
        std::unique_ptr<WatchedStore> w; std::unique_ptr<WatchlistStore> wl; std::unique_ptr<FollowedSeriesStore> fo;
        auto make = [&] {
            if (kind == "watched") w = std::make_unique<WatchedStore>(mem);
            else if (kind == "watchlist") wl = std::make_unique<WatchlistStore>(mem);
            else fo = std::make_unique<FollowedSeriesStore>(mem, pl);
        };
        try { make(); } catch (const std::exception&) { Json o = Json::object(); o.set("err", "x"); res.push(o); out.push(res); continue; }
        Json ops = c.get("ops");
        for (const auto& op : ops.items()) {
            std::string m = op.at(0).str();
            std::vector<Json> a = op.items(); a.erase(a.begin());
            Json o = Json::object();
            try {
                Json r;
                if (m == "new") make();
                else if (kind == "watched") r = run_watched(*w, m, a);
                else if (kind == "watchlist") r = run_watchlist(*wl, m, a);
                else r = run_followed(*fo, m, a);
                o.set("ok", r);
            } catch (const std::exception&) { o.set("err", "x"); }
            o.set("state", norm_state(mem));
            res.push(o);
        }
        out.push(res);
    }
    std::puts(out.dump(true, false).c_str());
}
