// Runs the scenarios of make_catalogclass_cases.py through the C++ Catalog (part 1).
#include <fstream>
#include <sstream>
#include "../core/catalog.h"
using namespace arm;

static std::string rep(const Json& v) { return v.is_null() ? "*" : py_str(v); }

struct Fake : CatalogClient {
    Json d; std::vector<std::string>& log; bool after = false;
    Fake(Json data, std::vector<std::string>& l) : d(std::move(data)), log(l) {}
    void chk(const std::string& name, const std::string& arg, bool show = true) {
        log.push_back(name + "(" + (show ? arg : "") + ")");
        const Json fails = d.get("fail");
        for (const auto& f : fails.items()) if (f.str() == name) throw std::runtime_error("boom");
    }
    static Json filter(const Json& rows, const Json& cat) {
        if (!rows.is_array() || cat.is_null() || (cat.is_string() && cat.str().empty())) return rows;
        Json out = Json::array();
        for (const auto& r : rows.items()) if (r.is_object() && py_str(or_(r.get("category_id"), Json(""))) == py_str(cat)) out.push(r);
        return out;
    }
    Json live_categories() override { chk("live_categories", "", false); return d.get("live_categories"); }
    Json live_streams(const Json& cat) override { chk("live_streams", rep(cat)); return cat.is_null() ? d.get("live_streams") : filter(d.get("live_streams"), cat); }
    Json vod_categories() override { chk("vod_categories", "", false); return after && d.has("vod_categories_after") ? d.get("vod_categories_after") : d.get("vod_categories"); }
    Json series_categories() override { chk("series_categories", "", false); return d.get("series_categories"); }
    Json vod_streams(const Json& cat) override { chk("vod_streams", rep(cat)); return filter(d.get("vod_streams"), cat); }
    Json series_list(const Json& cat) override { chk("series_list", rep(cat)); return filter(d.get("series_list"), cat); }
    Json vod_info(const Json& i) override { chk("vod_info", rep(i)); const Json m = d.get("vod_info"); const Json* p = m.find(py_str(i)); return p ? *p : Json::object(); }
    Json series_info(const Json& i) override { chk("series_info", rep(i)); const Json m = d.get("series_info"); const Json* p = m.find(py_str(i)); return p ? *p : Json::object(); }
    std::string live_url(const Json& i, const std::string& fmt) override { std::string f = fmt.empty() ? "ts" : fmt; log.push_back("live_url(" + rep(i) + "," + f + ")"); return "http://h/live/" + py_str(i) + "." + f; }
    std::string vod_url(const Json& i, const Json& ext) override { return "http://h/movie/" + py_str(i) + "." + (ext.is_null() ? "-" : py_str(ext)); }
    std::string episode_url(const Json& i, const Json& ext) override { return "http://h/series/" + py_str(i) + "." + (ext.is_null() ? "-" : py_str(ext)); }
    Json short_epg(const Json&, int) override { return Json::array(); }
    Json epg_table(const Json&) override { return Json::array(); }
    std::vector<std::string> timeshift_urls(const Json&, const NaiveTime&, long long) override { return {}; }
    void refetch_after(double w) override { log.push_back("refetch=" + py_float_repr(w)); after = true; }
};
struct Saved : SavedLists {
    Json d; std::vector<std::string>& log;
    Saved(const Json& data, std::vector<std::string>& l) : d(data), log(l) {}
    Json shared(const std::string& m) override { log.push_back("shared(" + m + ")"); return d.get("saved_" + m); }
};

static Json resolve(const Json& a) {
    if (a.is_object() && a.size() == 1 && a.has("$chan")) return chan_of(a.get("$chan"));
    return a;
}
static Json plain(const std::vector<Json>& v) { Json a = Json::array(); for (auto& x : v) a.push(x); return a; }
static Json strs(const std::vector<std::string>& v) { Json a = Json::array(); for (auto& x : v) a.push(Json(x)); return a; }
static Json as_set(std::vector<Json> v) {          // sorted as the Python runner sorts a set: by json.dumps
    std::stable_sort(v.begin(), v.end(), [](const Json& a, const Json& b) { return a.dump() < b.dump(); });
    return plain(v);
}
static Json state_of(const MemorySettings& m) {
    Json o = Json::object();
    for (const char* k : {"favorites", "history", "movie_favorites", "series_favorites"}) {
        auto it = m.m_.find(k);
        if (it == m.m_.end()) continue;
        auto j = Json::parse(it->second);
        if (!j) { o.set(k, it->second); continue; }
        if (std::string(k) == "history" && j->is_array()) for (auto& e : j->items()) if (e.is_object()) e.erase("_watched_at");
        o.set(k, *j);
    }
    return o;
}
static long long ll(const Json& j) { return static_cast<long long>(j.number()); }

int main(int, char** argv) {
    std::ifstream f(argv[1]);
    std::stringstream ss; ss << f.rdbuf();
    auto cases = Json::parse(ss.str());
    if (!cases) { std::fprintf(stderr, "bad cases\n"); return 2; }
    Json out = Json::array();
    for (const auto& c : cases->items()) {
        std::vector<std::string> log, notes;
        MemorySettings s;
        const Json init = c.get("init");
        for (const auto& kv : init.members()) s.set(kv.first, kv.second.str());
        std::unique_ptr<FavoriteStore> fav; std::unique_ptr<HistoryStore> hist, dummy;
        if (!c.get("nofavs").truthy()) fav = std::make_unique<FavoriteStore>(s, "favorites");
        if (!c.get("nohist").truthy()) hist = std::make_unique<HistoryStore>(s, "history");
        double clk = c.get("t0").number();
        Fake fk(c.get("data"), log);
        Catalog cat(fk, fav.get(), hist.get());
        cat.clock = [&] { return clk; };
        std::unique_ptr<FavoriteStore> mf, sf;
        if (!c.get("nomovie").truthy()) {
            mf = std::make_unique<FavoriteStore>(s, "movie_favorites", "stream_id");
            sf = std::make_unique<FavoriteStore>(s, "series_favorites", "series_id");
            cat.movie_favs = mf.get(); cat.series_favs = sf.get();
        }
        Saved saved(c.get("data"), log);
        if (c.get("data").get("saved").truthy()) cat.saved = &saved;
        cat.note = [&](const std::string& t) { notes.push_back(t); };
        Json res = Json::array();
        const Json ops = c.get("ops");
        for (const auto& op : ops.items()) {
            std::string m = op.at(0).str();
            std::vector<Json> a;
            for (size_t i = 1; i < op.size(); i++) a.push_back(resolve(op.at(i)));
            Json r;
            try {
                auto kind = [&] { return a[0].str(); };
                if (m == "advance") clk += a[0].number();
                else if (m == "set") { if (a[0].str() == "show_recent") cat.show_recent = a[1].boolean(); else cat.live_fmt = a[1].str(); }
                else if (m == "live_index") { r = Json::array(); for (const auto& e : *cat.live_index()) r.push(plain({Json(e.name), e.ch})); }
                else if (m == "trailers") r = cat.trailers();
                else if (m == "last_played") r = cat.last_played();
                else if (m == "categories") r = cat.categories();
                else if (m == "initial_category") r = Json(static_cast<int64_t>(cat.initial_category(static_cast<int>(ll(a[0])))));
                else if (m == "channels") r = plain(cat.channels(a[0]));
                else if (m == "url") r = Json(cat.url(a[0]));
                else if (m == "live_counts") r = cat.live_counts();
                else if (m == "category_logos") r = strs(a.size() > 1 ? cat.category_logos(a[0].str(), static_cast<size_t>(ll(a[1]))) : cat.category_logos(a[0].str()));
                else if (m == "search") r = plain(a.size() > 1 ? cat.search(a[0].str(), static_cast<size_t>(ll(a[1]))) : cat.search(a[0].str()));
                else if (m == "totals") r = cat.totals();
                else if (m == "library_check") { size_t from = log.size(); r = cat.library_check(); std::sort(log.begin() + static_cast<long>(from), log.end()); }
                else if (m == "search_vod") r = plain(a.size() > 2 ? cat.search_vod(kind(), a[1].str(), static_cast<size_t>(ll(a[2]))) : cat.search_vod(kind(), a[1].str()));
                else if (m == "vod_categories") r = cat.vod_categories(kind());
                else if (m == "vod_fav_ids") r = as_set(cat.vod_fav_ids(kind()));
                else if (m == "vod_fav_items") r = plain(cat.vod_fav_items(kind()));
                else if (m == "vod_fav_toggle") r = Json(cat.vod_fav_toggle(kind(), a[1]));
                else if (m == "vod_items") r = plain(cat.vod_items(kind(), a[1].str()));
                else if (m == "vod_detail") r = cat.vod_detail(a[0]);
                else if (m == "series_meta") r = cat.series_meta(a[0]);
                else if (m == "episodes") r = cat.episodes(a[0]);
                else if (m == "vod_url") r = Json(cat.vod_url(a[0], a[1].str()));
                else if (m == "episode_url") r = Json(cat.episode_url(a[0], a[1].str()));
                else if (m == "favourite_ids") r = as_set(cat.favourite_ids());
                else if (m == "toggle_favourite") r = Json(cat.toggle_favourite(a[0]));
                else if (m == "fav_lists") r = strs(cat.fav_lists());
                else if (m == "fav_items") r = plain(cat.fav_items(a[0].str()));
                else if (m == "fav_channels") r = plain(cat.fav_channels(a[0].str()));
                else if (m == "fav_lists_of") { std::vector<Json> v; for (auto& g : cat.fav_lists_of(a[0])) v.push_back(Json(g)); r = as_set(v); }
                else if (m == "fav_toggle_in") r = Json(cat.fav_toggle_in(a[0], a[1].str()));
                else if (m == "fav_new") r = Json(cat.fav_new(a[0].str()));
                else if (m == "fav_rename") r = Json(cat.fav_rename(a[0].str(), a[1].str()));
                else if (m == "fav_delete") r = Json(cat.fav_delete(a[0].str()));
                else if (m == "fav_shift") r = Json(static_cast<int64_t>(cat.fav_shift(a[0].str(), a[1], static_cast<int>(ll(a[2])))));
                else if (m == "fav_remove_many") r = Json(static_cast<int64_t>(cat.fav_remove_many(a[0].str(), a[1].items())));
                else if (m == "fav_move_many") r = Json(static_cast<int64_t>(cat.fav_move_many(a[0].items(), a[1].str(), a[2].str())));
                else if (m == "record_play") cat.record_play(a[0]);
                else throw std::runtime_error("unknown op " + m);
                { Json ok = Json::object(); ok.set("ok", r); res.push(ok); }
            } catch (const std::exception& e) {
                Json o = Json::object(); o.set("err", std::string(e.what()));
                res.push(o);
            }
        }
        Json o = Json::object();
        o.set("res", res); o.set("state", state_of(s)); o.set("calls", strs(log)); o.set("notes", strs(notes));
        o.set("trailers", cat.trailers());
        o.set("empty_note", cat.empty_note.empty() ? Json() : Json(cat.empty_note));
        out.push(o);
    }
    std::puts(out.dump(true).c_str());
    return 0;
}
