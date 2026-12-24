// The Catalog class of backend.py, part 1: categories, channels, search, films and shows, favourites, history.
// No threads and no network of its own: the provider is the abstract CatalogClient, the clock is injectable,
// and the caller decides what runs where. Rows are Json, as the Python hands out dicts.
// Part 2 (now/next, the guide's clock, catch-up) and part 3 (sport search) are not here yet.
#pragma once
#include <atomic>
#include <mutex>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <unordered_map>
#include "catalog_logic.h"
#include "packed_rows.h"
#include "stores.h"

namespace arm {

// A provider failure that carries the name Python would show for it ("HTTPError", "Timeout", ...).
struct ClientError : std::runtime_error {
    std::string kind;
    ClientError(std::string k, const std::string& msg) : std::runtime_error(msg), kind(std::move(k)) {}
};

// A wall-clock time with no zone, as a Python naive datetime: what the catch-up addresses are stamped with.
struct NaiveTime {
    int Y = 1970, m = 1, d = 1, H = 0, M = 0, S = 0, us = 0;
    std::string format(const char* fmt) const {  // strftime
        std::tm t{};
        t.tm_year = Y - 1900;
        t.tm_mon = m - 1;
        t.tm_mday = d;
        t.tm_hour = H;
        t.tm_min = M;
        t.tm_sec = S;
        char b[64];
        std::strftime(b, sizeof b, fmt, &t);
        return b;
    }
    double timestamp() const {  // read as local time
        std::tm t{};
        t.tm_year = Y - 1900;
        t.tm_mon = m - 1;
        t.tm_mday = d;
        t.tm_hour = H;
        t.tm_min = M;
        t.tm_sec = S;
        t.tm_isdst = -1;
        return static_cast<double>(std::mktime(&t)) + us / 1e6;
    }
};

// What Catalog asks of a provider. Rows are Json (a list, or whatever the provider sent); a call may throw.
struct CatalogClient {
    virtual ~CatalogClient() = default;
    virtual Json live_categories() = 0;
    virtual Json live_streams(const Json& category) = 0;  // null = every channel
    virtual Json vod_categories() = 0;
    virtual Json series_categories() = 0;
    virtual Json vod_streams(const Json& category) = 0;  // null, "" or an id; the first two mean every film
    virtual Json series_list(const Json& category) = 0;
    virtual Json vod_info(const Json& id) = 0;
    virtual Json series_info(const Json& id) = 0;
    virtual std::string live_url(const Json& id, const std::string& fmt = "") = 0;
    virtual std::string vod_url(const Json& id, const Json& ext) = 0;
    virtual std::string episode_url(const Json& id, const Json& ext) = 0;
    virtual void refetch_after(double when) = 0;
    virtual Json short_epg(const Json& id, int limit) = 0;
    virtual Json epg_table(const Json& id) = 0;
    virtual std::vector<std::string> timeshift_urls(const Json& id, const NaiveTime& start, long long minutes) = 0;
};

// One channel's programmes in start order, shared by every channel that uses the same guide data.
struct Schedule {
    virtual ~Schedule() = default;
    virtual size_t size() const = 0;
    virtual double start(size_t i) const = 0;
    virtual double stop(size_t i) const = 0;
    virtual std::string_view title(size_t i) const = 0;
    virtual std::string_view desc(size_t i) const = 0;
};

// The XMLTV guide, as far as Catalog reads it.
struct XmltvSource {
    virtual ~XmltvSource() = default;
    virtual bool ensure_loaded() = 0;
    virtual Json current_programme(const Json& item) = 0;  // {"title", "start_timestamp"} or null
    virtual std::vector<Json> programmes_in(const Json& item, double lo, double hi) = 0;
    virtual const Schedule* sched_for(const Json& item) = 0;  // null when the channel has none; the same pointer for a shared one
    virtual Json entry(const Schedule& s, size_t i) = 0;      // {"title", "description", "start_timestamp", "stop_timestamp"}
    virtual double max_prog_secs() = 0;
};

// The playlist kept on disk (backend's CachedClient): the full film and show lists, shared, not copied.
struct SavedLists {
    virtual ~SavedLists() = default;
    virtual std::shared_ptr<const PackedRows> packed(const std::string&) {
        return nullptr;
    }  // the same list as compact text, when it is kept so
    virtual Json shared(const std::string& method) = 0;  // "vod_streams" or "series_list"; null or [] when there is none
};

class Catalog {
public:
    CatalogClient& client;
    FavoriteStore* favs = nullptr;
    HistoryStore* history = nullptr;
    FavoriteStore* movie_favs = nullptr;
    FavoriteStore* series_favs = nullptr;
    SavedLists* saved = nullptr;
    bool show_recent = true;
    std::string live_fmt = "ts";
    std::function<void(const std::string&)> note;
    std::function<double()> clock = [] {
        using namespace std::chrono;
        return duration_cast<duration<double>>(system_clock::now().time_since_epoch()).count();
    };
    std::string empty_note;
    std::string stream_note, pid;  // where streams come from when not the API's address; the playlist's id
    XmltvSource* xmltv = nullptr;
    std::optional<double> epg_shift;  // the user's shift in seconds; none = work it out
    std::optional<double> auto_shift;
    std::optional<double> server_offset;  // the provider's clock against UTC
    std::function<void(double)> on_shift;
    std::function<void(double)> sleep = [](double) {};
    std::function<void(std::function<void()>)> spawn = [](std::function<void()> f) { f(); };  // the caller may run it on a thread
    bool detecting = false;
    static constexpr int XMLTV_POOL = 200, XMLTV_NEED = 20, XMLTV_MIN = 2, WEEK_DAYS = 7, ARCHIVE_MAX_DAYS = 7, EPG_LIMIT = 24;

    explicit Catalog(CatalogClient& c, FavoriteStore* f = nullptr, HistoryStore* h = nullptr) : client(c), favs(f), history(h) {}

    void say(const std::string& text) {
        if (note) {
            try {
                note(text);
            } catch (...) {
            }
        }
    }

    // -- categories and channels ---------------------------------------------------------------------------------------
    Json categories() {
        std::vector<Json> provider;
        Json rows = client.live_categories();
        bool pieces = rows.is_string() || rows.is_object();
        if (pieces && (rows.is_string() ? !rows.str().empty() : rows.size() > 0)) throw std::runtime_error("AttributeError");
        for (const auto& r : rows_of(rows)) {
            if (!r.is_object()) throw std::runtime_error("AttributeError");
            std::string cid = py_str(or_(r.get("category_id"), Json("")));
            if (!cid.empty())
                provider.push_back(
                    obj({{"id", Json(cid)}, {"name", Json(py_strip(py_str(or_(r.get("category_name"), Json("?")))))}}));
        }
        Json out = Json::array();
        out.push(obj({{"id", Json(FAV_ID)}, {"name", Json("\xE2\x98\x85 Favourites")}}));
        out.push(
            obj({{"id", Json(ALL_ID)}, {"name", Json("All channels")}}));  // every channel of the playlist, whatever its group
        auto lists = fav_lists();
        for (size_t i = 1; i < lists.size(); i++)
            if (!fav_items(lists[i]).empty())
                out.push(obj({{"id", Json(FAV_LIST + lists[i])}, {"name", Json("\xE2\x98\x85 " + fav_label(lists[i]))}}));
        out.push(obj({{"id", Json(RECENT_ID)}, {"name", Json("Recently watched")}}));
        for (auto& p : provider) out.push(p);
        return out;
    }

    int initial_category(int ncats) {
        int base = (show_recent ? 2 : 1) + 1;  // Favourites, All channels, then Recently watched, then the provider's groups
        if (!channels(FAV_ID).empty()) return 0;
        if (show_recent && !channels(RECENT_ID).empty()) return 2;
        return ncats > base ? base : 0;
    }

    std::vector<Json> channels(const Json& category_id) {
        std::string cid = py_str(category_id);
        if (starts_with(cid, FAV_LIST)) return fav_channels(cid.substr(FAV_LIST.size()));
        if (category_id.is_string() && cid == FAV_ID) {
            std::vector<Json> out;
            if (favs)
                for (const auto& r : favs->items()) {
                    Json c = chan_of(r);
                    if (c.truthy()) out.push_back(c);
                }
            return out;
        }
        if (category_id.is_string() && cid == RECENT_ID) return recent();
        if (category_id.is_string() && cid == ALL_ID) {  // every channel in the provider's order, numbered 1, 2, 3...
            std::vector<Json> every;
            Json all = client.live_streams(Json());
            for (const auto& r : rows_of(all)) {
                Json c = chan_of(r);
                if (c.is_null()) continue;
                c.set("num", static_cast<int64_t>(every.size() + 1));
                every.push_back(c);
            }
            return every;
        }
        std::vector<Json> out;
        Json rows = client.live_streams(category_id);
        for (const auto& r : rows_of(rows)) {
            Json c = chan_of(r);
            if (c.truthy()) out.push_back(c);
        }
        rebase_nums(out);
        std::vector<std::pair<std::pair<long long, std::string>, size_t>> keys;
        for (size_t i = 0; i < out.size(); i++) {
            long long n = out[i].get("num").integer();
            keys.push_back({{n ? n : (1LL << 30), py_lower(out[i].get("name").str())}, i});
        }
        std::stable_sort(keys.begin(), keys.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        std::vector<Json> sorted;
        for (auto& k : keys) sorted.push_back(out[k.second]);
        return sorted;
    }

    std::vector<Json> recent() {
        std::vector<Json> out;
        if (!history) return out;
        for (const auto& e : history->items()) {
            if (!(e.get("_kind") == Json("live"))) continue;
            Json sid = e.get("stream_id");
            Json row = Json::object();
            row.set("stream_id", sid.is_null() ? e.get("_key") : sid);
            row.set("num", e.get("num"));
            row.set("name", e.get("name"));
            row.set("stream_icon", e.get("stream_icon"));
            row.set("tv_archive", e.get("tv_archive"));
            row.set("tv_archive_duration", e.get("tv_archive_duration"));
            Json c = chan_of(row);
            if (c.truthy()) out.push_back(c);
        }
        return out;
    }

    std::string url(const Json& stream_id) {
        if (live_fmt == "m3u8") return client.live_url(stream_id, "m3u8");
        return client.live_url(stream_id);
    }

    // (lower-case name, channel) for every live channel in numbered order; built once per ten minutes.
    struct IndexEntry {
        std::string name;
        Json ch;
    };
    using LiveIndex = std::vector<IndexEntry>;
    std::shared_ptr<const LiveIndex> live_index() {
        std::lock_guard<std::recursive_mutex> lk(live_mx_);  // the channel counts, the search index and the screens all ask for
                                                             // it at start-up: one builds it, the others wait
        double now = clock();
        if (live_idx_ && now - live_idx_time_ < 600) return live_idx_;
        const std::map<std::string, std::string> cats = cat_names();
        auto out = std::make_shared<LiveIndex>();
        std::unordered_map<std::string, std::vector<size_t>> by_cat;  // category id -> positions in *out
        Json rows = client.live_streams(Json());
        for (const auto& row : rows_of(rows)) {
            Json ch = chan_of(row);
            if (ch.is_null()) continue;
            std::string catid = py_str(or_(row.get("category_id"), Json("")));
            ch.set("catid", catid);
            auto it = cats.find(catid);
            ch.set("cat", it == cats.end() ? std::string() : it->second);
            size_t pos = out->size();
            out->push_back({py_lower(ch.get("name").str()), ch});
            by_cat[catid].push_back(pos);
        }
        for (auto& g : by_cat) {  // numbers as the category list shows them
            std::vector<Json> chans;
            for (size_t p : g.second) chans.push_back((*out)[p].ch);
            rebase_nums(chans);
            for (size_t k = 0; k < g.second.size(); k++) (*out)[g.second[k]].ch = chans[k];
        }
        std::stable_sort(out->begin(), out->end(), [](const IndexEntry& a, const IndexEntry& b) {
            long long na = a.ch.get("num").integer(), nb = b.ch.get("num").integer();
            long long ka = na ? na : (1LL << 30), kb = nb ? nb : (1LL << 30);
            if (ka != kb) return ka < kb;
            return a.name < b.name;
        });
        live_idx_ = out;
        live_idx_time_ = now;
        return live_idx_;
    }

    // {category id: n}, in the order the categories are first met.
    Json live_counts() {
        Json out = Json::object();
        for (const auto& e : *live_index()) {
            std::string k = e.ch.get("catid").str();
            out.set(k, Json(static_cast<int64_t>((out.has(k) ? out.get(k).integer() : 0) + 1)));
        }
        return out;
    }

    std::vector<std::string> category_logos(const std::string& category_id, size_t limit = 200) {
        std::set<std::string> seen;
        std::vector<std::string> out;
        for (const auto& e : *live_index()) {
            std::string u = py_str(or_(e.ch.get("icon"), Json("")));
            if (e.ch.get("catid").str() == category_id && !u.empty() && !seen.count(u)) {
                seen.insert(u);
                out.push_back(u);
                if (out.size() >= limit) break;
            }
        }
        return out;
    }

    // Live channels whose name holds every word of the query.
    std::vector<Json> search(const std::string& query, size_t limit = 300) {
        auto words = words_of(py_lower(query));
        std::vector<Json> out;
        if (words.empty()) return out;
        for (const auto& e : *live_index()) {
            bool all = true;
            for (auto& w : words)
                if (e.name.find(w) == std::string::npos) {
                    all = false;
                    break;
                }
            if (all) {
                out.push_back(e.ch);
                if (out.size() >= limit) break;
            }
        }
        return out;
    }

    // -- totals, library check -----------------------------------------------------------------------------------------
    Json totals() {
        Json out = Json::object();
        std::vector<std::pair<std::string, int64_t>> got;
        try {
            got.push_back({"live", static_cast<int64_t>(live_index()->size())});
        } catch (const std::exception& e) {
            say(std::string("totals live: ") + e.what());
        }
        for (const char* name : {"movies", "shows"}) {
            try {
                got.push_back({name, static_cast<int64_t>(row_source(name).size())});
            } catch (const std::exception& e) {
                say(std::string("totals ") + name + ": " + e.what());
            }
        }
        for (auto& g : got)
            if (g.second) out.set(g.first, Json(g.second));
        return out;
    }

    Json library_check() {
        Json out = Json::object();
        struct Spec {
            const char* name;
            int kind;
            const char* key;
        };  // kind: 0 live, 1 films, 2 shows
        for (Spec sp : {Spec{"live", 0, "stream_id"}, Spec{"movies", 1, "stream_id"}, Spec{"shows", 2, "series_id"}}) {
            try {
                auto full = [&](const Json& cat) -> Json {
                    if (sp.kind == 0) return client.live_streams(cat);
                    return sp.kind == 1 ? client.vod_streams(cat) : client.series_list(cat);
                };
                // the full list is asked with None, as the Python does (the film and show calls take "" or None alike)
                std::vector<Json> whole = ids(full(Json()), sp.key);
                Json cats = sp.kind == 0   ? client.live_categories()
                            : sp.kind == 1 ? client.vod_categories()
                                           : client.series_categories();
                std::vector<std::string> cat_ids;
                if (cats.truthy())
                    for (const auto& x : cats.items())
                        if (x.is_object()) cat_ids.push_back(py_str(or_(x.get("category_id"), Json(""))));
                IdSet in_whole, uni;
                for (auto& id : whole) in_whole.add(id);
                size_t by_category = 0, only = 0;
                for (auto& cid : cat_ids)
                    for (auto& id : ids(full(Json(cid)), sp.key))
                        if (uni.add(id)) {
                            by_category++;
                            if (!in_whole.has(id)) only++;
                        }
                out.set(sp.name, obj({{"all", Json(static_cast<int64_t>(whole.size()))},
                                      {"by_category", Json(static_cast<int64_t>(by_category))},
                                      {"only_in_categories", Json(static_cast<int64_t>(only))},
                                      {"categories", Json(static_cast<int64_t>(cat_ids.size()))}}));
            } catch (const std::exception& e) {
                say(std::string("library check ") + sp.name + ": " + e.what());
            }
        }
        say("library check: " + py_repr(out));
        return out;
    }

    // -- films and shows -----------------------------------------------------------------------------------------------
    // Every film ("movies") or show row, from the saved list when there is one, else from the provider.
    std::vector<Json> all_rows(const std::string& kind) {
        std::string method = kind == "movies" ? "vod_streams" : "series_list";
        if (saved) {
            Json rows = saved->shared(method);
            if (rows.truthy()) return rows.items();
        }
        Json rows = kind == "movies" ? client.vod_streams(Json("")) : client.series_list(Json(""));
        return rows.is_array() ? rows.items() : std::vector<Json>{};
    }

    // Every film or show as a source of rows read one at a time: from the saved list's compact text when it has one.
    struct RowSource {
        std::shared_ptr<const PackedRows> pk;
        std::vector<Json> rows;
        size_t size() const { return pk ? pk->size() : rows.size(); }
        Json at(size_t i) const { return pk ? pk->at(i) : rows[i]; }
    };
    RowSource row_source(const std::string& kind) {
        RowSource rs;
        std::string method = kind == "movies" ? "vod_streams" : "series_list";
        if (saved) rs.pk = saved->packed(method);
        if (!rs.pk) rs.rows = all_rows(kind);
        return rs;
    }
    struct VodIndex {
        std::vector<std::string> names;
        std::vector<uint32_t> src;
        RowSource rows;
        Json row(size_t k) const { return rows.at(src[k]); }
    };
    std::shared_ptr<const VodIndex> vod_index(const std::string& kind) {
        std::lock_guard<std::recursive_mutex> lk(vod_mx_);  // built once, whoever asks first
        double now = clock();
        auto& slot = vod_idx_[kind];
        if (slot.second && now - slot.first < 10800) return slot.second;
        bool movies = kind == "movies";
        const char* idkey = movies ? "stream_id" : "series_id";
        auto idx = std::make_shared<VodIndex>();
        idx->rows = row_source(kind);
        for (size_t i = 0; i < idx->rows.size(); i++) {
            const Json r = idx->rows.at(i);
            if (!r.is_object()) continue;
            Json id = ident_of(r.get(idkey));
            if (id.is_null()) continue;
            std::string nm = py_lower(py_strip(py_str(or_(r.get("name"), Json("")))));
            idx->names.push_back(nm.empty() ? py_str(id) : nm);
            idx->src.push_back(static_cast<uint32_t>(i));
        }
        slot = {now, idx};
        return idx;
    }

    std::vector<Json> search_vod(const std::string& kind, const std::string& query, size_t limit = 40) {
        std::string lowered = py_lower(query);
        auto words = words_of(lowered);
        std::vector<Json> out;
        if (words.empty()) return out;
        std::string first = py_strip(lowered);
        auto idx = vod_index(kind);
        struct Hit {
            bool later;
            const std::string* name;
            size_t k;
        };
        std::vector<Hit> hits;
        for (size_t k = 0; k < idx->names.size(); k++) {
            const std::string& n = idx->names[k];
            bool all = true;
            for (auto& w : words)
                if (n.find(w) == std::string::npos) {
                    all = false;
                    break;
                }
            if (all) hits.push_back({!starts_with(n, first), &n, k});
        }
        std::stable_sort(hits.begin(), hits.end(),
                         [](const Hit& a, const Hit& b) { return a.later != b.later ? a.later < b.later : *a.name < *b.name; });
        bool movies = kind == "movies";
        for (size_t i = 0; i < hits.size() && i < limit; i++) {
            Json it = vod_row(idx->row(hits[i].k), movies);
            if (it.truthy()) out.push_back(it);
        }
        return out;
    }

    Json vod_categories(const std::string& kind) {
        auto ask = [&] { return kind == "movies" ? client.vod_categories() : client.series_categories(); };
        Json rows = ask();
        if (!rows.truthy()) {
            client.refetch_after(clock());
            rows = ask();
        }
        Json out = Json::array();
        if (rows.is_array())
            for (const auto& r : rows.items()) {
                Json rr = r.truthy() ? r : Json::object();
                if (!rr.is_object()) throw std::runtime_error("AttributeError");
                std::string cid = py_str(or_(rr.get("category_id"), Json("")));
                if (cid.empty()) continue;
                out.push(obj({{"id", Json(cid)}, {"name", Json(py_strip(py_str(or_(rr.get("category_name"), Json("?")))))}}));
            }
        return out;
    }

    FavoriteStore* vod_store(const std::string& kind) { return (kind == "movies" || kind == "movie") ? movie_favs : series_favs; }

    std::vector<Json> vod_fav_ids(const std::string& kind) {
        std::vector<Json> out;
        FavoriteStore* st = vod_store(kind);
        if (!st) return out;
        IdSet seen;
        for (const auto& g : st->groups())
            for (const auto& x : g.second) {
                Json v = x.get(st->id_key());
                if (!v.is_null() && seen.add(v)) out.push_back(v);
            }
        return out;
    }

    std::vector<Json> vod_fav_items(const std::string& kind) {
        std::vector<Json> out;
        FavoriteStore* st = vod_store(kind);
        if (!st) return out;
        bool movies = kind == "movies" || kind == "movie";
        IdSet seen;
        for (const auto& g : st->group_names()) {
            for (const auto& gr : st->groups()) {
                if (gr.first != g) continue;
                for (const auto& r : gr.second) {
                    Json row = vod_row(r, movies);
                    if (row.truthy() && seen.add(row.get("id"))) out.push_back(row);
                }
                break;
            }
        }
        return out;
    }

    bool vod_fav_toggle(const std::string& kind, const Json& item) {
        FavoriteStore* st = vod_store(kind);
        if (!st) return false;
        bool movies = kind == "movies" || kind == "movie";
        Json ident = item.get("id");
        bool on;
        if (has_id(vod_fav_ids(kind), ident)) {
            st->remove(ident);
            on = false;
        } else {
            Json snap = Json::object();
            snap.set(st->id_key(), ident);
            snap.set("name", dflt(item, "name", Json("")));
            snap.set(movies ? "stream_icon" : "cover", dflt(item, "icon", Json("")));
            snap.set("container_extension", dflt(item, "ext", Json("")));
            snap.set("plot", dflt(item, "plot", Json("")));
            snap.set("rating", dflt(item, "rating", Json("")));
            snap.set("year", dflt(item, "year", Json("")));
            snap.set("genre", dflt(item, "genre", Json("")));
            st->add(FAV_DEFAULT_GROUP, snap);
            on = true;
        }
        return on;
    }

    // {"id", "name", "icon", "sub", ...} per film or show, in the provider's order, the first `most` of them; kept for a quarter
    // of an hour.
    std::vector<Json> vod_items(const std::string& kind, const std::string& category_id, size_t most = SIZE_MAX) {
        auto first = [most](const std::vector<Json>& all) {
            return std::vector<Json>(all.begin(), all.begin() + static_cast<long>(std::min(most, all.size())));
        };
        bool movies = kind == "movies";
        double now = clock();
        {
            std::lock_guard<std::mutex> lk(vodc_mx_);
            for (auto& c : vod_cache_)
                if (c.kind == kind && c.cat == category_id && now - c.time < 900) return first(c.rows);
        }
        std::vector<Json> out;
        if (category_id.empty() && saved) {
            RowSource rs = row_source(kind);
            for (size_t i = 0; i < rs.size() && out.size() < most; i++) {
                Json row = vod_row(rs.at(i), movies);
                if (row.truthy()) out.push_back(row);
            }
            return out;
        }
        Json rows = movies ? client.vod_streams(Json(category_id)) : client.series_list(Json(category_id));
        if (rows.is_array())
            for (const auto& r : rows.items()) {
                Json row = vod_row(r, movies);
                if (row.truthy()) out.push_back(row);
            }
        if (out.empty()) {
            std::lock_guard<std::mutex> g(vodc_mx_);
            empty_note =
                "category " + (category_id.empty() ? std::string("all") : category_id) + " (" + kind + "): the provider sent " +
                (rows.is_array() ? std::to_string(rows.size()) + " rows, none usable" : py_type_name(rows) + ", not a list");
        } else {
            remember_vod(kind, category_id, now, out);
        }
        if (out.size() > most) out.resize(most);
        return out;
    }
    std::string last_empty_note() {
        std::lock_guard<std::mutex> g(vodc_mx_);
        return empty_note;
    }
    void remember_vod(const std::string& kind, const std::string& category_id, double now, const std::vector<Json>& out) {
        std::lock_guard<std::mutex> lk(vodc_mx_);
        bool replaced = false;
        for (auto& c : vod_cache_)
            if (c.kind == kind && c.cat == category_id) {
                c.time = now;
                c.rows = out;
                replaced = true;
            }
        if (!replaced) vod_cache_.push_back({kind, category_id, now, out});
        while (vod_cache_.size() > 12) {  // only the last dozen categories are kept
            size_t oldest = 0;
            for (size_t i = 1; i < vod_cache_.size(); i++)
                if (vod_cache_[i].time < vod_cache_[oldest].time) oldest = i;
            vod_cache_.erase(vod_cache_.begin() + static_cast<long>(oldest));
        }
    }

    // What the provider says about one film, the non-empty fields only; {} for a show.
    Json vod_detail(const Json& item) {
        if (!(item.get("kind") == Json("movie"))) return Json::object();
        if (!item.has("id")) throw std::runtime_error("KeyError");
        Json data = client.vod_info(item.get("id"));
        Json info = data.is_object() ? data.get("info") : Json();
        if (!info.is_object()) info = Json::object();
        Json movie_data = data.is_object() ? or_(data.get("movie_data"), Json::object()) : Json();
        if (data.is_object() && !movie_data.is_object()) throw std::runtime_error("AttributeError");
        Json ext = data.is_object() ? or_(item.get("ext"), movie_data.get("container_extension")) : Json("");
        auto s = [&](const Json& v) { return py_str(or_(v, Json(""))); };
        std::string ext_s = ext.truthy() ? py_str(ext) : std::string();
        std::string reldate = s(or_(info.get("releasedate"), info.get("release_date")));
        std::string dur = fmt_duration(info.get("duration_secs"));
        if (dur.empty()) dur = s(info.get("duration"));
        std::string orig = s(info.get("o_name"));
        std::string released = cp_len(reldate) > 4 ? reldate : "";
        Json rows = Json::array();
        for (auto& r : file_rows(ext_s, info)) rows.push(r);
        Json out = Json::object();
        out.set("plot", s(or_(info.get("plot"), info.get("description"))));
        out.set("cast", s(or_(info.get("cast"), info.get("actors"))));
        out.set("director", s(info.get("director")));
        out.set("genre", s(info.get("genre")));
        out.set("duration", dur);
        out.set("backdrop", first_of(info.get("backdrop_path")));
        out.set("rating", clean_rating(info.get("rating")));
        out.set("year", cp_prefix(reldate, 4));
        out.set("file", file_info(ext_s, info));
        out.set("trailer", trailer_url(or_(info.get("youtube_trailer"), info.get("trailer"))));
        out.set("released", released);
        out.set("country", s(info.get("country")));
        out.set("age", s(or_(info.get("age"), info.get("mpaa_rating"))));
        out.set("original", py_casefold(orig) != py_casefold(s(item.get("name"))) ? orig : std::string());
        out.set("added", added_date(data.is_object() ? movie_data.get("added") : Json()));
        out.set("fileRows", rows);
        if (rows.size() <= 1) {
            Json md = data.is_object() && data.get("movie_data").is_object() ? data.get("movie_data") : Json::object();
            std::vector<std::string> a, b;
            for (const auto& kv : info.members()) a.push_back(kv.first);
            for (const auto& kv : md.members()) b.push_back(kv.first);
            std::sort(a.begin(), a.end());
            std::sort(b.begin(), b.end());
            out.set("_keys", "info: " + join(a, ",") + "; movie_data: " + join(b, ","));
        }
        Json kept = Json::object();
        for (const auto& kv : out.members())
            if (kv.second.truthy()) kept.set(kv.first, kv.second);
        return kept;
    }

    Json series_meta(const Json& item) {
        if (!item.has("id")) throw std::runtime_error("KeyError");
        Json data = client.series_info(item.get("id"));
        Json info = data.is_object() ? data.get("info") : Json();
        if (!info.is_object()) info = Json::object();
        auto s = [&](const Json& v) { return py_str(or_(v, Json(""))); };
        return obj({{"genre", Json(s(info.get("genre")))},
                    {"cast", Json(s(or_(info.get("cast"), info.get("actors"))))},
                    {"director", Json(s(info.get("director")))},
                    {"country", Json(s(info.get("country")))},
                    {"year",
                     Json(cp_prefix(s(or_(or_(info.get("releaseDate"), info.get("releasedate")), info.get("release_date"))), 4))},
                    {"rating", Json(clean_rating(info.get("rating")))}});
    }

    // Every episode of a series, flat, in season and episode order.
    Json episodes(const Json& series_id) {
        Json data = client.series_info(series_id);
        Json eps = data.is_object() ? data.get("episodes") : Json();
        std::vector<std::pair<Json, Json>> groups;
        if (eps.is_object())
            for (const auto& kv : eps.members()) groups.push_back({Json(kv.first), kv.second});
        else if (eps.is_array()) {
            int64_t n = 1;
            for (const auto& x : eps.items()) groups.push_back({Json(n++), x});
        }
        Json sinfo = data.is_object() ? data.get("info") : Json();
        if (!sinfo.is_object()) sinfo = Json::object();
        set_trailer(series_id, trailer_url(or_(sinfo.get("youtube_trailer"), sinfo.get("trailer"))));
        Json back = sinfo.get("backdrop_path");
        Json first_back = back.is_array() && back.truthy() ? back.at(0) : Json("");
        std::string cover = py_str(or_(or_(sinfo.get("cover"), first_back), Json("")));
        struct Ep {
            long long season, num;
            Json row;
        };
        std::vector<Ep> out;
        for (const auto& g : groups) {
            if (!g.second.is_array()) continue;
            for (const auto& e : g.second.items()) {
                if (!e.is_object() || ident_of(e.get("id")).is_null()) continue;
                Json info = e.get("info").is_object() ? e.get("info") : Json::object();
                long long s = 0, n = 0;
                if (auto v = py_int(or_(e.get("season"), g.first))) s = *v;
                if (auto v = py_int(or_(e.get("episode_num"), Json(0)))) n = *v;
                auto str = [&](const Json& v) { return py_str(or_(v, Json(""))); };
                std::string pic = py_str(or_(or_(info.get("movie_image"), info.get("cover_big")), Json(cover)));
                std::string ext = str(e.get("container_extension"));
                Json row = Json::object();
                row.set("id", ident_of(e.get("id")));
                row.set("season", static_cast<int64_t>(s));
                row.set("num", static_cast<int64_t>(n));
                row.set("title", py_str(or_(e.get("title"), Json("Episode " + std::to_string(n)))));
                row.set("plot", str(or_(or_(or_(info.get("plot"), info.get("description")), info.get("overview")),
                                        info.get("synopsis"))));
                row.set("icon", art_url(pic, "w300"));
                row.set("big", art_url(pic, "w780"));
                row.set("own_picture", or_(info.get("movie_image"), info.get("cover_big")).truthy());
                row.set("dur", str(info.get("duration")));
                row.set("air", cp_prefix(str(or_(info.get("releasedate"), info.get("air_date"))), 10));
                row.set("ext", ext);
                row.set("file",
                        file_info(e.get("container_extension").truthy() ? py_str(e.get("container_extension")) : "", info));
                Json fr = Json::array();
                for (auto& r : file_rows(e.get("container_extension").truthy() ? py_str(e.get("container_extension")) : "", info))
                    fr.push(r);
                row.set("fileRows", fr);
                out.push_back({s, n, row});
            }
        }
        std::stable_sort(out.begin(), out.end(),
                         [](const Ep& a, const Ep& b) { return a.season != b.season ? a.season < b.season : a.num < b.num; });
        Json res = Json::array();
        for (auto& e : out) res.push(e.row);
        return res;
    }

    Json trailers() const {
        std::lock_guard<std::mutex> g(trailer_mx_);
        Json o = Json::object();
        for (auto& t : trailers_) o.set(t.first, t.second);
        return o;
    }

    std::string vod_url(const Json& id, const std::string& ext = "") {
        return client.vod_url(id, ext.empty() ? Json() : Json(ext));
    }
    std::string episode_url(const Json& id, const std::string& ext = "") {
        return client.episode_url(id, ext.empty() ? Json() : Json(ext));
    }

    // -- favourites and history ----------------------------------------------------------------------------------------
    std::vector<Json> favourite_ids() {
        std::vector<Json> out;
        if (!favs) return out;
        IdSet seen;
        for (const auto& r : favs->items()) {
            if (!r.is_object()) continue;
            Json id = ident_of(r.get("stream_id"));
            if (!id.is_null() && seen.add(id)) out.push_back(id);
        }
        return out;
    }

    bool toggle_favourite(const Json& ch) {
        if (!favs) return false;
        need_channel(ch);
        bool on;
        if (favs->is_favorite(ch.get("key"))) {
            favs->remove(ch.get("key"));
            on = false;
        } else {
            favs->add(FAV_DEFAULT_GROUP, ch.get("raw"));
            on = true;
        }
        return on;
    }

    static std::string fav_label(const std::string& group) { return group == FAV_DEFAULT_GROUP ? "Main" : group; }

    std::vector<std::string> fav_lists() {
        std::vector<std::string> out{FAV_DEFAULT_GROUP};
        if (favs)
            for (auto& g : favs->group_names())
                if (g != FAV_DEFAULT_GROUP) out.push_back(g);
        return out;
    }
    std::vector<Json> fav_items(const std::string& group) {
        if (!favs) return {};
        return favs->items(group.empty() ? std::nullopt : std::optional<std::string>(group));
    }
    std::vector<Json> fav_channels(const std::string& group) {
        std::vector<Json> out;
        for (const auto& r : fav_items(group)) {
            Json c = chan_of(r);
            if (c.truthy()) out.push_back(c);
        }
        return out;
    }
    std::vector<std::string> fav_lists_of(const Json& ch) {
        if (!favs) return {};
        need_channel(ch);
        return favs->groups_for(ch.get("key"));
    }

    bool fav_toggle_in(const Json& ch, const std::string& group) {
        if (!favs) return false;
        need_channel(ch);
        auto in = favs->groups_for(ch.get("key"));
        if (std::find(in.begin(), in.end(), group) != in.end()) {
            favs->remove(ch.get("key"), group);
            return false;
        }
        favs->add(group, ch.get("raw"));
        return true;
    }

    std::string fav_new(const std::string& name_in = "") {
        if (!favs) return "";
        std::set<std::string> taken;
        for (const auto& g : favs->groups()) taken.insert(py_lower(g.first));
        std::string name = join(words_of(name_in), " ");
        if (name.empty()) {
            for (const char* idea : {"Sport", "News", "Kids", "Movies", "Music", "Family", "Documentaries"})
                if (!taken.count(py_lower(idea))) {
                    name = idea;
                    break;
                }
            for (int n = 2; name.empty(); n++)
                if (!taken.count("list " + std::to_string(n))) name = "List " + std::to_string(n);
        } else if (taken.count(py_lower(name)))
            return "";
        favs->ensure_group(name);
        return name;
    }

    bool fav_rename(const std::string& old_name, const std::string& new_in) {
        std::string nw = join(words_of(new_in), " ");
        if (!favs || old_name == FAV_DEFAULT_GROUP || nw.empty() || !has_group(old_name)) return false;
        std::string low = py_lower(nw);
        for (const auto& g : favs->groups())
            if (g.first != old_name && py_lower(g.first) == low) return false;
        favs->rename_raw(old_name, nw);
        return true;
    }

    bool fav_delete(const std::string& group) {
        if (!favs || group == FAV_DEFAULT_GROUP || !has_group(group)) return false;
        std::vector<Json> items;
        for (const auto& g : favs->groups())
            if (g.first == group) items = g.second;
        favs->remove_group(group);
        for (const auto& it : items) favs->add(FAV_DEFAULT_GROUP, it);
        return true;
    }

    // Move one favourite up (-1) or down (+1) in its list; returns its new position (unchanged at either end), -1 when it is not
    // there.
    int fav_shift(const std::string& group, const Json& ident, int delta) {
        auto items = fav_items(group);
        std::vector<std::string> rows;
        for (const auto& x : items) rows.push_back(py_str(x.get("stream_id")));
        std::string id = py_str(ident);
        auto it = std::find(rows.begin(), rows.end(), id);
        if (!favs || it == rows.end()) return -1;
        int i = static_cast<int>(it - rows.begin());
        int j = std::max(0, std::min(static_cast<int>(rows.size()) - 1, i + delta));
        if (j != i) {
            std::string moved = rows[static_cast<size_t>(i)];
            rows.erase(rows.begin() + i);
            rows.insert(rows.begin() + j, moved);
            std::vector<Json> idents;
            for (auto& r : rows) {
                Json pick;
                for (const auto& x : items)
                    if (py_str(x.get("stream_id")) == r)
                        pick = x.get("stream_id");  // the last of equal texts, as a dict keeps it
                idents.push_back(pick);
            }
            favs->reorder(group, idents);
        }
        return j;
    }

    int fav_remove_many(const std::string& group, const std::vector<Json>& idents) {
        if (!favs) return 0;
        int n = 0;
        std::vector<std::pair<std::string, Json>> have;
        for (const auto& x : fav_items(group)) {
            std::string k = py_str(x.get("stream_id"));
            bool set = false;
            for (auto& h : have)
                if (h.first == k) {
                    h.second = x.get("stream_id");
                    set = true;
                }
            if (!set) have.push_back({k, x.get("stream_id")});
        }
        for (const auto& i : idents) {
            std::string k = py_str(i);
            for (auto& h : have)
                if (h.first == k) {
                    favs->remove(h.second, group);
                    n++;
                    break;
                }
        }
        return n;
    }

    int fav_move_many(const std::vector<Json>& idents, const std::string& source, const std::string& target) {
        if (!favs || source == target) return 0;
        std::set<std::string> want;
        for (auto& i : idents) want.insert(py_str(i));
        std::vector<Json> items;
        for (const auto& x : fav_items(source))
            if (want.count(py_str(x.get("stream_id")))) items.push_back(x);
        favs->move(items, target, source);
        return static_cast<int>(items.size());
    }

    void record_play(const Json& ch) {
        if (!history) return;
        need_channel(ch);
        Json raw = ch.get("raw");
        Json extra = Json::object();
        extra.set("stream_id", ch.get("key"));
        extra.set("num", raw.get("num"));
        extra.set("tv_archive", raw.get("tv_archive"));
        extra.set("tv_archive_duration", raw.get("tv_archive_duration"));
        std::string u = url(ch.get("id"));
        Json icon = ch.get("icon").truthy() ? ch.get("icon") : Json();
        history->add(u, ch.get("name"), icon, ch.get("key"), "live", extra);
    }

    Json last_played() {
        auto r = recent();
        return r.empty() ? Json() : r[0];
    }

    // -- the guide's clock -----------------------------------------------------------------------------------------------
    // The user's own shift (none = work it out) and the one found earlier, if any.
    void set_shift(std::optional<double> own, std::optional<double> found) {
        std::lock_guard<std::mutex> g(shift_mx_);
        epg_shift = own;
        auto_shift = found;
    }
    void detect_again() {
        std::lock_guard<std::mutex> g(shift_mx_);
        detecting = false;
    }
    // Once: work the provider's clock out from the XMLTV guide (the caller's `spawn` decides where it runs).
    void start_detect() {
        {
            std::lock_guard<std::mutex> g(shift_mx_);
            if (detecting || !xmltv || epg_shift || auto_shift) return;
            detecting = true;
        }
        spawn([this] { detect(); });
    }
    void detect() {
        std::optional<double> shift;
        try {
            shift = xmltv_shift();
        } catch (const std::exception& e) {
            say(std::string("guide: comparing with the XMLTV guide failed (") + e.what() + ")");
            return;
        }
        if (!shift) {
            say("guide: the XMLTV guide had too few matching programmes to tell the provider's clock");
            return;
        }
        {
            std::lock_guard<std::mutex> g(shift_mx_);
            auto_shift = shift;
        }
        char b[64];
        std::snprintf(b, sizeof b, "%+.2f", *shift / 3600);
        say(std::string("guide: compared with the XMLTV guide, the provider's times are ") + b + " h out; " +
            (*shift != 0 ? "correcting them" : "they are right"));
        if (on_shift) {
            try {
                on_shift(*shift);
            } catch (...) {
            }
        }
    }

    // Seconds to add to the provider's programme times so they agree with the XMLTV guide; none when too few programmes match.
    std::optional<double> xmltv_shift() {
        if (!xmltv || !xmltv->ensure_loaded()) return std::nullopt;
        auto norm = [](const std::string& t) {
            std::vector<char32_t> keep;
            for (char32_t c : to_cps(py_lower(t)))
                if (py_isalnum_cp(c)) keep.push_back(c);
            return from_cps(keep);
        };
        std::vector<std::pair<long long, int>> votes;
        int seen = 0;
        std::vector<Json> pool;
        Json all = client.live_streams(Json());
        for (const auto& r : rows_of(all))
            if (r.is_object() && r.get("epg_channel_id").truthy()) pool.push_back(r);
        size_t step = std::max<size_t>(1, pool.size() / XMLTV_POOL);
        for (size_t i = 0; i < pool.size() && i < static_cast<size_t>(XMLTV_POOL) * 4; i += step) {
            const Json& r = pool[i];
            Json item = Json::object();
            item.set("epg_channel_id", r.get("epg_channel_id"));
            item.set("name", r.get("name"));
            Json cur = xmltv->current_programme(item);
            if (!cur.truthy()) continue;
            Json rows;
            try {
                rows = client.short_epg(r.get("stream_id"), EPG_LIMIT);
            } catch (const std::exception&) {
                continue;
            }
            if (!cur.has("title") || !cur.has("start_timestamp")) throw std::runtime_error("KeyError");
            std::string want = norm(py_str(or_(cur.get("title"), Json(""))));
            std::optional<long long> best;
            if (rows.is_array())
                for (const auto& e : rows.items()) {
                    if (!e.is_object()) continue;
                    Json raw = or_(e.get("title"), Json(""));
                    std::string title = e.get("_plain").truthy() ? py_str(raw) : b64_any(raw);
                    if (norm(title) != want) continue;
                    auto a = epg_time(e, "start_timestamp", "start");
                    if (!a) continue;
                    long long d = static_cast<long long>(std::nearbyint((cur.get("start_timestamp").number() - *a) / 900)) * 900;
                    if (std::llabs(d) <= 6 * 3600 && (!best || std::llabs(d) < std::llabs(*best))) best = d;
                }
            if (!best) continue;
            bool found = false;
            for (auto& v : votes)
                if (v.first == *best) {
                    v.second++;
                    found = true;
                }
            if (!found) votes.push_back({*best, 1});
            seen++;
            if (seen >= XMLTV_NEED) break;
        }
        if (votes.empty()) return std::nullopt;
        std::vector<std::pair<long long, int>> top = votes;
        std::stable_sort(top.begin(), top.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
        std::string line;
        for (size_t i = 0; i < top.size() && i < 5; i++)
            line += (i ? ", " : "") + std::to_string(top[i].first) + ": " + std::to_string(top[i].second);
        say("guide: XMLTV comparison votes (seconds: channels) " + line + "; this computer's clock says " +
            local_text(clock(), "%H:%M"));
        auto [d, n] = top[0];
        if (n < XMLTV_MIN || n * 2 < seen) return std::nullopt;
        return static_cast<double>(d);
    }

    // Seconds to add to the provider's programme times. Many panels stamp them in the server's zone as if it were UTC, so every
    // programme is an hour out; the provider's own "now playing" flag says which programme is on.
    double guide_shift(const std::vector<std::pair<double, double>>& flagged) {
        std::lock_guard<std::mutex> g(shift_mx_);
        if (epg_shift) return *epg_shift;
        if (auto_shift) return *auto_shift;
        double now = clock();
        for (const auto& f : flagged) {
            double s = f.first, e = f.second;
            if (s - 300 <= now && now < e + 300) {
                auto_shift = 0.0;
                return 0.0;
            }
            for (int k : {-1, 1, -2, 2, -3, 3}) {
                if (s + k * 3600 - 300 <= now && now < e + k * 3600 + 300) {
                    auto_shift = k * 3600.0;
                    say("guide: the provider's times are " + std::to_string(std::abs(k)) + " hour(s) " +
                        (k < 0 ? "ahead" : "behind") + "; correcting them");
                    return *auto_shift;
                }
            }
        }
        return 0.0;
    }

    // -- guide search ---------------------------------------------------------------------------------------------------
    Json search_guide(const std::string& query, size_t limit = 60, bool titles_only = false) {
        Json out = Json::array();
        XmltvSource* x = xmltv;
        if (!x) return out;
        double now = clock();
        std::vector<Json> raw;
        for (const auto& e : *live_index()) raw.push_back(e.ch.get("raw"));
        std::vector<Json> found = guide_hits(*x, raw, query, now, now + WEEK_DAYS * 86400.0, limit * 4, titles_only);
        for (const auto& p : found) {
            Json ch = chan_of(p.get("_channel"));
            if (ch.is_null()) continue;
            double st = p.get("start_timestamp").number(), sp = p.get("stop_timestamp").number();
            Json o = Json::object();
            o.set("title", py_str(or_(p.get("title"), Json(""))));
            o.set("desc", py_str(or_(p.get("description"), Json(""))));
            o.set("start", st);
            o.set("stop", sp);
            o.set("now", st <= now && now < sp);
            o.set("channel", ch);
            out.push(o);
            if (out.size() >= limit) break;
        }
        return out;
    }

    void warm_search(bool guide = true) {
        auto attempt = [&](const std::function<void()>& fn) {
            try {
                fn();
            } catch (const std::exception& e) {
                say(std::string("search warm-up: ") + e.what());
            }
        };
        attempt([&] { live_index(); });
        attempt([&] { vod_index("movies"); });
        attempt([&] { vod_index("shows"); });
        attempt([&] {
            if (guide && xmltv) xmltv->ensure_loaded();
        });
    }

    // -- now / next, the week, catch-up ------------------------------------------------------------------------------------
    // How many days back the provider keeps this channel (0: none).
    static int archive_days(const Json& ch) {
        Json raw = ch.truthy() ? or_(ch.get("raw"), Json::object()) : Json::object();
        if (!raw.is_object()) throw std::runtime_error("AttributeError");
        auto arch = py_int(or_(raw.get("tv_archive"), Json(0)));
        if (!arch || *arch <= 0) return 0;
        auto days = py_int(or_(raw.get("tv_archive_duration"), Json(0)));
        if (!days) return 0;
        long long d = *days ? *days : 3;
        return static_cast<int>(std::max<long long>(1, std::min<long long>(ARCHIVE_MAX_DAYS, d)));
    }

    // Candidate catch-up addresses for the programme of ch that ran from start to stop, best guess first.
    std::vector<std::string> catchup_urls(const Json& ch, double start, double stop) {
        long long mins = std::max<long long>(1, static_cast<long long>((stop - start) / 60 + 0.5)) + 2;
        try {
            if (!ch.has("id")) return {};
            Json id = ch.get("id");
            std::vector<std::string> first;
            if (server_offset)
                first = client.timeshift_urls(id, utc_fields(start + *server_offset),
                                              mins);  // the archive is stamped in the provider's own wall clock
            else {
                double sh = guide_shift({});
                first = client.timeshift_urls(id, local_fields(start - sh), mins);
            }
            if (first.size() > 2) first.resize(2);
            std::vector<std::string> rest = client.timeshift_urls(id, local_fields(start), mins);
            for (const auto& u : rest)
                if (std::find(first.begin(), first.end(), u) == first.end()) first.push_back(u);
            return first;
        } catch (const std::exception&) {
            return {};
        }
    }

    // Everything the provider's two guide calls give for ch, with the clock correction, in start order.
    // `why` says what went wrong.
    std::vector<Json> provider_progs(const Json& ch, std::string& why) {
        double shift = guide_shift({});
        std::vector<std::pair<double, Json>> seen;
        Json cid = ch.truthy() ? ch.get("id") : Json();
        if (cid.is_null() || (cid.is_string() && cid.str().empty())) {
            why = "no channel id";
            return {};
        }
        for (int call = 0; call < 2; call++) {
            Json rows;
            try {
                rows = call == 0 ? client.epg_table(cid) : client.short_epg(cid, 500);
            } catch (const std::exception& e) {
                std::string name = "Exception";
                if (auto* ce = dynamic_cast<const ClientError*>(&e)) name = ce->kind;
                why = name + ": " + cp_prefix(scrub(e.what()), 120);
                continue;
            }
            if (!rows.is_array()) continue;
            for (const auto& e : rows.items()) {
                if (!e.is_object()) continue;
                auto start = epg_time(e, "start_timestamp", "start"), stop = epg_time(e, "stop_timestamp", "end");
                Json title = or_(e.get("title"), Json(""));
                bool plain = e.get("_plain").truthy();
                Json t = plain ? title : Json(b64_any(title));
                if (!t.truthy() || !start || !stop) continue;
                Json d = or_(e.get("description"), Json(""));
                double a = *start + shift;
                bool dup = false;
                for (auto& sn : seen)
                    if (sn.first == a) {
                        dup = true;
                        break;
                    }
                if (dup) continue;
                Json o = Json::object();
                o.set("start", a);
                o.set("stop", *stop + shift);
                o.set("title", t);
                o.set("desc", plain ? d : Json(b64_any(d)));
                seen.push_back({a, o});
            }
        }
        std::stable_sort(seen.begin(), seen.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        std::vector<Json> out;
        for (auto& sn : seen) out.push_back(sn.second);
        return out;
    }

    // The provider's guide for ch, asked again after a pause when it comes back empty.
    std::vector<Json> provider_progs_retry(const Json& ch, int tries = 3) {
        std::vector<Json> out;
        for (int n = 0; n < tries; n++) {
            std::string why;
            out = provider_progs(ch, why);
            if (!out.empty()) break;
            say("guide for " + py_str(ch.get("name")) + ": empty answer" + (why.empty() ? "" : " (" + why + ")") +
                (n + 1 < tries ? ", asking again" : ""));
            if (n + 1 < tries) sleep(1.5 * (n + 1));
        }
        return out;
    }

    // {"progs": [...]}: the programmes of the next week for ch; the XMLTV guide first, the provider's own tables where it ends.
    Json week_progs(const Json& ch) {
        double now = clock();
        double hi = now + WEEK_DAYS * 86400.0;
        long long back_s =
            static_cast<long long>(archive_days(ch)) * 86400 + 3600;  // a channel with catch-up also gets what has been shown
        double back = static_cast<double>(back_s ? back_s : 3600);
        double lo = now - back;
        std::vector<Json> progs;
        XmltvSource* x = xmltv;
        try {
            if (x && x->ensure_loaded()) {
                for (const auto& p : x->programmes_in(or_(ch.get("raw"), Json::object()), lo, hi)) {
                    Json o = Json::object();
                    o.set("start", p.get("start_timestamp").number());
                    o.set("stop", p.get("stop_timestamp").number());
                    o.set("title", py_str(or_(p.get("title"), Json(""))));
                    o.set("desc", py_str(or_(p.get("description"), Json(""))));
                    progs.push_back(o);
                }
            }
        } catch (const std::exception&) {
            progs.clear();
        }
        double have = progs.empty() ? 0.0 : progs.back().get("stop").number();
        std::vector<Json> theirs;
        auto provider = [&]() -> std::vector<Json>& {
            std::string why;
            if (theirs.empty()) theirs = back > 3600 ? provider_progs_retry(ch) : provider_progs(ch, why);
            return theirs;
        };
        if (back > 3600 && !progs.empty() && progs[0].get("start").number() > lo + 3600) {
            double first = progs[0].get("start").number();
            std::vector<Json> past;
            for (const auto& p : provider())
                if (p.get("stop").number() > lo && p.get("start").number() < first) past.push_back(p);
            say("guide past for " + py_str(ch.get("name")) + ": " + std::to_string(past.size()) +
                " programmes from the provider");
            past.insert(past.end(), progs.begin(), progs.end());
            progs = past;
        }
        if (have < hi - 86400) {  // XMLTV stops short of the week
            std::vector<Json> more;
            for (const auto& p : provider())
                if (p.get("start").number() >= have && p.get("stop").number() > lo) more.push_back(p);
            if (!said_week_.exchange(true)) {
                auto last = [&](const std::vector<Json>& ps) {
                    return ps.empty() ? std::string("nothing") : local_text(ps.back().get("stop").number(), "%a %d %H:%M");
                };
                say("guide week for " + py_str(ch.get("name")) + ": XMLTV has " + std::to_string(progs.size()) +
                    " programmes to " + last(progs) + "; the provider adds " + std::to_string(more.size()) + " to " + last(more));
            }
            progs.insert(progs.end(), more.begin(), more.end());
        }
        Json out = Json::object();
        out.set("progs", plain_array(progs));
        return out;
    }

    // {"now", "next", "until", "until_ts", "progs"} from the provider's short guide; {} when it has none or the call fails.
    Json now_next(const Json& stream_id) {
        Json rows;
        try {
            rows = client.short_epg(stream_id, EPG_LIMIT);
            if (!rows.truthy()) rows = client.epg_table(stream_id);  // some panels only have the day table
        } catch (const std::exception&) {
            return Json::object();
        }
        struct P {
            double a, b;
            Json title, desc;
        };
        std::vector<P> parsed;
        std::vector<std::pair<double, double>> flagged;
        if (rows.is_array())
            for (const auto& e : rows.items()) {
                if (!e.is_object()) continue;
                auto start = epg_time(e, "start_timestamp", "start"), stop = epg_time(e, "stop_timestamp", "end");
                Json raw = or_(e.get("title"), Json(""));
                bool plain = e.get("_plain").truthy();
                Json title = plain ? raw : Json(b64_any(raw));
                if (!sampled_.exchange(true)) {
                    say("guide sample: start=" + py_repr(e.get("start")) + " start_timestamp=" +
                        py_repr(e.get("start_timestamp")) + " now_playing=" + py_repr(e.get("now_playing")) +
                        "; this computer's clock says " + local_text(clock(), "%Y-%m-%d %H:%M:%S"));
                }
                if (title.truthy() && stop) {
                    Json d = or_(e.get("description"), Json(""));
                    double a = start ? *start : *stop;
                    parsed.push_back({a, *stop, title, plain ? d : Json(b64_any(d))});
                    std::string np = py_lower(py_str(or_(e.get("now_playing"), Json(""))));
                    if (np == "1" || np == "true" || np == "yes") flagged.push_back({a, *stop});
                }
            }
        double shift = guide_shift(flagged);
        if (flagged.empty()) start_detect();
        if (shift != 0) {
            for (auto& p : parsed) {
                p.a += shift;
                p.b += shift;
            }
            if (!parsed.empty() && !said_shown_.exchange(true)) {
                const P& a0 = parsed[0];
                say("guide shown: " + py_repr(a0.title) + " starts " + local_text(a0.a, "%H:%M") + " (provider said " +
                    local_text(a0.a - shift, "%H:%M") + ", shift " + signed_int(shift) + " s)");
            }
        }
        std::stable_sort(parsed.begin(), parsed.end(), [](const P& x, const P& y) { return x.a < y.a; });
        std::vector<Json> progs;
        for (auto& p : parsed) {
            Json o = Json::object();
            o.set("start", p.a);
            o.set("stop", p.b);
            o.set("title", p.title);
            o.set("desc", p.desc);
            progs.push_back(o);
        }
        double now = clock();
        std::optional<std::pair<Json, double>> cur;
        Json nxt = Json("");
        for (const auto& p : parsed) {
            if (p.b <= now) continue;
            if (p.a <= now) {
                if (!cur) cur = std::make_pair(p.title, p.b);
            } else if (!py_str(nxt).empty()) {
            } else
                nxt = p.title;
        }
        if (!cur && !nxt.truthy()) return Json::object();
        Json out = Json::object();
        out.set("now", cur ? cur->first : Json(""));
        out.set("next", nxt);
        out.set("progs", plain_array(progs));
        if (cur) {
            out.set("until", local_text(cur->second, "%H:%M"));
            out.set("until_ts", cur->second);
        }
        return out;
    }

private:
    // `for row in rows`: a list gives its rows; a text or a dict gives pieces that are never rows; None or a number cannot be
    // looped over.
    static std::vector<Json> rows_of(const Json& rows) {
        if (rows.is_array()) return rows.items();
        if (rows.is_string() || rows.is_object()) return {};
        throw std::runtime_error("TypeError");
    }
    static void need_channel(const Json& ch) {
        if (!ch.is_object()) throw std::runtime_error("TypeError");
    }  // ch["key"] of None
    static Json plain_array(const std::vector<Json>& v) {
        Json a = Json::array();
        for (auto& x : v) a.push(x);
        return a;
    }
    static std::string b64_any(const Json& v) {
        return !v.truthy() ? std::string() : v.is_string() ? b64_text(v.str()) : py_str(v);
    }  // b64(): text that is not text comes back as str()
    static std::string signed_int(double v) {
        long long n = static_cast<long long>(v);
        return (n >= 0 ? "+" : "") + std::to_string(n);
    }  // "%+d"
    static std::string local_text(double ts, const char* fmt) {
        std::time_t t = static_cast<std::time_t>(std::floor(ts));
        std::tm tm{};
        localtime_r(&t, &tm);
        char b[64];
        std::strftime(b, sizeof b, fmt, &tm);
        return b;
    }
    // datetime.fromtimestamp(ts): the fields in local time or UTC, the fraction rounded to the microsecond.
    static NaiveTime fields_of(double ts, bool utc) {
        double whole;
        double frac = std::modf(ts, &whole);
        long long us = static_cast<long long>(std::nearbyint(frac * 1e6));
        if (us >= 1000000) {
            whole += 1;
            us -= 1000000;
        } else if (us < 0) {
            whole -= 1;
            us += 1000000;
        }
        std::time_t t = static_cast<std::time_t>(whole);
        std::tm tm{};
        if (!(utc ? gmtime_r(&t, &tm) : localtime_r(&t, &tm))) throw std::runtime_error("OverflowError");
        NaiveTime n;
        n.Y = tm.tm_year + 1900;
        n.m = tm.tm_mon + 1;
        n.d = tm.tm_mday;
        n.H = tm.tm_hour;
        n.M = tm.tm_min;
        n.S = tm.tm_sec;
        n.us = static_cast<int>(us);
        return n;
    }
    static NaiveTime local_fields(double ts) { return fields_of(ts, false); }
    static NaiveTime utc_fields(double ts) { return fields_of(ts, true); }
    std::vector<Json> guide_hits(XmltvSource& x, const std::vector<Json>& items, const std::string& query, double w0, double w1,
                                 size_t limit, bool titles_only) {
        std::vector<Json> out;
        if (!x.ensure_loaded()) return out;

        std::string q = py_lower(py_strip(query));
        if (q.empty()) return out;
        std::map<const Schedule*, std::vector<size_t>> per;
        std::set<std::string> seen;
        std::unordered_map<std::string_view, bool> checked;  // the same title or description is met many times
        auto has_query = [&](std::string_view text) {
            auto [it, first] = checked.try_emplace(text, false);
            if (first) it->second = py_lower(std::string(text)).find(q) != std::string::npos;
            return it->second;
        };
        for (const auto& item : items) {
            const Schedule* sched = x.sched_for(item);
            if (!sched) continue;
            auto it = per.find(sched);
            if (it == per.end()) {
                size_t n = sched->size();
                size_t lo = 0, hi = n;
                double want = w0 - x.max_prog_secs();
                while (lo < hi) {
                    size_t mid = (lo + hi) / 2;
                    if (sched->start(mid) < want)
                        lo = mid + 1;
                    else
                        hi = mid;
                }
                size_t j = lo;
                std::vector<size_t> hits;
                for (; j < n && sched->start(j) < w1; j++)
                    if (sched->stop(j) > w0 && (has_query(sched->title(j)) || (!titles_only && has_query(sched->desc(j)))))
                        hits.push_back(j);
                it = per.emplace(sched, std::move(hits)).first;
            }
            for (size_t j : it->second) {
                std::string key =
                    py_repr(item.get("name")) + "\x01" + py_float_repr(sched->start(j)) + "\x01" + std::string(sched->title(j));
                if (!seen.insert(key).second) continue;
                Json e = x.entry(*sched, j);
                e.set("_channel", item);
                out.push_back(e);
            }
        }
        std::stable_sort(out.begin(), out.end(), [](const Json& a, const Json& b) {
            return a.get("start_timestamp").number() < b.get("start_timestamp").number();
        });
        if (out.size() > limit) out.resize(limit);
        return out;
    }
    static Json obj(std::initializer_list<std::pair<const char*, Json>> kv) {
        Json o = Json::object();
        for (auto& p : kv) o.set(p.first, p.second);
        return o;
    }
    static Json dflt(const Json& o, const char* key, const Json& d) {
        const Json* p = o.find(key);
        return p ? *p : d;
    }  // dict.get(key, default)
    static std::vector<std::string> words_of(const std::string& s) {
        std::vector<std::string> out;
        std::vector<char32_t> cur;
        for (char32_t c : to_cps(s)) {
            if (is_space_cp(c)) {
                if (!cur.empty()) {
                    out.push_back(from_cps(cur));
                    cur.clear();
                }
            } else
                cur.push_back(c);
        }
        if (!cur.empty()) out.push_back(from_cps(cur));
        return out;
    }
    static std::string py_type_name(const Json& j) {
        switch (j.type()) {
        case Json::Null: return "NoneType";
        case Json::Bool: return "bool";
        case Json::Int: return "int";
        case Json::Double: return "float";
        case Json::String: return "str";
        case Json::Array: return "list";
        default: return "dict";
        }
    }
    static bool has_id(const std::vector<Json>& v, const Json& id) {
        for (const auto& x : v)
            if (py_eq(x, id)) return true;
        return false;
    }
    static std::vector<Json> ids(const Json& rows, const char* key) {
        std::vector<Json> out;
        IdSet seen;
        if (rows.truthy())
            for (const auto& r : rows.items()) {
                if (!r.is_object()) continue;
                Json id = ident_of(r.get(key));
                if (!id.is_null() && seen.add(id)) out.push_back(id);
            }
        return out;
    }
    bool has_group(const std::string& g) const {
        for (const auto& x : favs->groups())
            if (x.first == g) return true;
        return false;
    }
    void set_trailer(const Json& id, const std::string& url) {
        std::string k = py_str(id);
        std::lock_guard<std::mutex> g(trailer_mx_);
        for (auto& t : trailers_)
            if (t.first == k) {
                t.second = url;
                return;
            }
        trailers_.push_back({k, url});
    }
    const std::map<std::string, std::string>& cat_names() {
        std::lock_guard<std::recursive_mutex> lk(live_mx_);
        double now = clock();
        if (!have_catnames_ || now - catnames_time_ > 600) {
            std::map<std::string, std::string> names;
            try {
                Json rows = client.live_categories();
                for (const auto& r : rows.items()) {
                    if (!r.is_object()) throw std::runtime_error("AttributeError");
                    names[py_str(or_(r.get("category_id"), Json("")))] = py_str(or_(r.get("category_name"), Json("")));
                }
            } catch (...) {
            }
            catnames_ = names;
            catnames_time_ = now;
            have_catnames_ = true;
        }
        return catnames_;
    }

    struct VodCacheEntry {
        std::string kind, cat;
        double time;
        std::vector<Json> rows;
    };
    std::recursive_mutex live_mx_, vod_mx_;
    std::mutex vodc_mx_;             // vod_cache_ and empty_note
    std::mutex shift_mx_;            // epg_shift, auto_shift and detecting
    mutable std::mutex trailer_mx_;  // trailers_
    std::vector<VodCacheEntry> vod_cache_;
    std::map<std::string, std::pair<double, std::shared_ptr<const VodIndex>>> vod_idx_;
    std::shared_ptr<const LiveIndex> live_idx_;
    double live_idx_time_ = 0;
    std::map<std::string, std::string> catnames_;
    double catnames_time_ = 0;
    bool have_catnames_ = false;
    std::vector<std::pair<std::string, std::string>> trailers_;
    std::atomic<bool> sampled_{false}, said_week_{false}, said_shown_{false};
};

}  // namespace arm
