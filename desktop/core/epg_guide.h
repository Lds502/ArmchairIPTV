// The XMLTV guide (dopeiptv providers/epg.py: XmltvGuide, prune_epg_caches; Armchair's backend.py: TrimmedGuide, trim_guide).
//
// One thing differs on purpose: the parsed guide is kept next to the cached XML as <cache>.armidx, a file of this program's own
// (never the Python app's .pkl, which only Python can read). The XML cache itself (gzip) is the same file in both apps.
#pragma once
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>
#include "box_logic.h"
#include "catalog.h"
#include "catalog_logic.h"
#include "epg_parse.h"
#include "fsutil.h"
#include "http.h"
#include "list_cache.h"

namespace arm::epg {

// ---- the index file
// -----------------------------------------------------------------------------------------------------------------
namespace detail {
inline void put32(std::string& o, uint32_t v) {
    for (int i = 0; i < 4; i++) o += static_cast<char>((v >> (8 * i)) & 0xff);
}
inline void put64(std::string& o, uint64_t v) {
    for (int i = 0; i < 8; i++) o += static_cast<char>((v >> (8 * i)) & 0xff);
}
inline void put_str(std::string& o, const std::string& s) {
    put32(o, static_cast<uint32_t>(s.size()));
    o += s;
}
struct Reader {
    const std::string& s;
    size_t i = 0;
    explicit Reader(const std::string& d) : s(d) {}
    size_t left() const { return s.size() - i; }
    void need(size_t n) const {
        if (n > left()) throw GuideError("index cut short");
    }
    uint32_t u32() {
        need(4);
        uint32_t v = 0;
        for (int k = 0; k < 4; k++)
            v |= static_cast<uint32_t>(static_cast<unsigned char>(s[i + static_cast<size_t>(k)])) << (8 * k);
        i += 4;
        return v;
    }
    uint64_t u64() {
        need(8);
        uint64_t v = 0;
        for (int k = 0; k < 8; k++)
            v |= static_cast<uint64_t>(static_cast<unsigned char>(s[i + static_cast<size_t>(k)])) << (8 * k);
        i += 8;
        return v;
    }
    std::string str() {
        uint32_t n = u32();
        need(n);
        std::string r = s.substr(i, n);
        i += n;
        return r;
    }
};
constexpr uint32_t INDEX_VERSION = 1;
constexpr const char* INDEX_MAGIC = "ARMIDX";
}  // namespace detail

// The stored form of a parsed guide: gzip of a small binary layout (texts once, then every channel's columns), ended by a mark.
inline std::string index_blob(const GuideData& g) {
    using namespace detail;
    std::string o;
    put32(o, INDEX_VERSION);
    const TextPool& pool = *g.pool;
    put64(o, pool.arena().size());
    o += pool.arena();
    put32(o, static_cast<uint32_t>(pool.offsets().size()));
    for (uint32_t v : pool.offsets()) put32(o, v);
    put32(o, static_cast<uint32_t>(g.by_id.size()));
    for (const auto& kv : g.by_id) {
        const CompactSchedule& s = *kv.second;
        put_str(o, kv.first);
        put32(o, static_cast<uint32_t>(s.size()));
        for (int64_t v : s.starts) put64(o, static_cast<uint64_t>(v));
        for (int64_t v : s.stops) put64(o, static_cast<uint64_t>(v));
        for (uint32_t v : s.titles) put32(o, v);
        for (uint32_t v : s.descs) put32(o, v);
    }
    put32(o, static_cast<uint32_t>(g.by_name.size()));
    for (const auto& kv : g.by_name) {
        put_str(o, kv.first);
        put_str(o, kv.second);
    }
    put32(o, 0xA5A5A5A5u);
    return std::string(INDEX_MAGIC) + std::string(1, '\x01') + gzip_bytes(o, 3);
}

// The guide in an index_blob(); none when it is damaged, cut short or from another version.
inline std::optional<GuideData> read_index_blob(const std::string& blob) {
    using namespace detail;
    try {
        size_t m = std::strlen(INDEX_MAGIC);
        if (blob.size() < m + 1 || blob.compare(0, m, INDEX_MAGIC) != 0 || blob[m] != '\x01') return std::nullopt;
        std::string body = gunzip_all(blob.substr(m + 1));
        Reader r(body);
        if (r.u32() != INDEX_VERSION) return std::nullopt;
        uint64_t arena_n = r.u64();
        if (arena_n > r.left()) return std::nullopt;
        std::string arena = body.substr(r.i, static_cast<size_t>(arena_n));
        r.i += static_cast<size_t>(arena_n);
        uint32_t noff = r.u32();
        if (noff < 2 || static_cast<uint64_t>(noff) * 4 > r.left()) return std::nullopt;
        std::vector<uint32_t> off(noff);
        for (auto& v : off) v = r.u32();
        if (off[0] != 0 || off.back() != arena.size()) return std::nullopt;
        for (size_t k = 1; k < off.size(); k++)
            if (off[k] < off[k - 1]) return std::nullopt;
        const uint32_t texts = noff - 1;  // ids 0 .. noff-2
        GuideData g;
        auto pool = TextPool::from_parts(std::move(arena), std::move(off));
        g.pool = pool;
        uint32_t nch = r.u32();
        for (uint32_t c = 0; c < nch; c++) {
            std::string id = r.str();
            uint32_t n = r.u32();
            if (static_cast<uint64_t>(n) * 24 > r.left()) return std::nullopt;
            auto s = std::make_shared<CompactSchedule>();
            s->pool = pool;
            s->starts.resize(n);
            s->stops.resize(n);
            s->titles.resize(n);
            s->descs.resize(n);
            for (auto& v : s->starts) v = static_cast<int64_t>(r.u64());
            for (auto& v : s->stops) v = static_cast<int64_t>(r.u64());
            for (auto& v : s->titles) {
                v = r.u32();
                if (v >= texts) return std::nullopt;
            }
            for (auto& v : s->descs) {
                v = r.u32();
                if (v >= texts) return std::nullopt;
            }
            if (g.index.count(id)) return std::nullopt;
            g.add(std::move(id), std::move(s));
        }
        uint32_t nn = r.u32();
        for (uint32_t k = 0; k < nn; k++) {
            std::string a = r.str();
            std::string b = r.str();
            g.by_name[a] = b;
        }
        if (r.u32() != 0xA5A5A5A5u || r.left() != 0) return std::nullopt;
        return g;
    } catch (const GuideError&) {
        return std::nullopt;
    }
}

// What a guide's body is inside a <tv ...> ... </tv>, to sit beside another guide's (epg._tv_body); throws when it is not XMLTV.
inline std::string tv_body(const std::string& data) {
    size_t start = data.find("<tv");
    if (start == std::string::npos) throw GuideError("not an XMLTV guide");
    size_t open_end = data.find('>', start);
    size_t end = data.rfind("</tv>");
    if (open_end == std::string::npos) throw GuideError("not an XMLTV guide");
    if (open_end > 0 && data[open_end - 1] == '/') return "";
    size_t stop = (end != std::string::npos && end > open_end) ? end : data.size();
    return data.substr(open_end + 1, stop - open_end - 1);
}

// Delete the cached guides (XML cache, index) and provider lists of playlists that no longer exist; how many files went
// (epg.prune_epg_caches).
inline int prune_epg_caches(const std::string& dir, const std::vector<std::string>& keep_ids) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::exists(dir, ec)) return 0;
    std::set<std::string> keep(keep_ids.begin(), keep_ids.end());
    keep.erase("");
    keep.insert("default");
    int removed = 0;
    std::vector<std::pair<std::string, bool>> names;  // (name, is a directory)
    for (const auto& e : fs::directory_iterator(dir, ec)) names.push_back({e.path().filename().string(), e.is_directory(ec)});
    auto ends = [](const std::string& s, const std::string& suf) {
        return s.size() >= suf.size() && s.compare(s.size() - suf.size(), suf.size(), suf) == 0;
    };
    for (const auto& n : names) {
        const std::string& f = n.first;
        if (f.compare(0, 4, "epg_") != 0 || f.find(".xml", 4) == std::string::npos) continue;
        std::string name = f.substr(4), pid;
        bool hit = false;
        for (const char* suf : {".xml.pkl", ".xml.armidx", ".xml"}) {
            if (ends(name, suf)) {
                pid = name.substr(0, name.size() - std::strlen(suf));
                hit = true;
                break;
            }
        }
        if (!hit || keep.count(pid)) continue;
        std::error_code e2;
        if (fs::remove(fs::path(dir) / f, e2)) removed++;
    }
    for (const auto& n : names) {
        const std::string& f = n.first;
        if (f.compare(0, 6, "lists_") != 0) continue;
        std::string pid;
        bool hit = false;
        for (const char* suf : {".json", ".d"})
            if (ends(f, suf)) {
                pid = f.substr(6, f.size() - 6 - std::strlen(suf));
                hit = true;
                break;
            }
        if (!hit || f.size() < 6 + std::strlen(".d") || keep.count(pid)) continue;
        std::error_code e2;
        bool ok = n.second ? fs::remove_all(fs::path(dir) / f, e2) > 0 : fs::remove(fs::path(dir) / f, e2);
        if (ok && !e2) removed++;
    }
    return removed;
}

// The cached XML of a playlist: epg_<id>.xml in the cache folder.
inline std::string epg_cache_path(const std::string& cache_dir, const std::string& playlist_id) {
    return (std::filesystem::path(cache_dir) / ("epg_" + (playlist_id.empty() ? std::string("default") : playlist_id) + ".xml"))
        .string();
}

// Settings > Guide: what the loaded guide keeps (backend.trim_guide). A guide cut down is a new one: the schedules are copies.
inline std::shared_ptr<const GuideData> trim_guide(const std::shared_ptr<const GuideData>& g, int keep_days, bool store_desc,
                                                   double now) {
    if (!g || g->by_id.empty() || (keep_days >= 7 && store_desc)) return g;
    double cutoff = now - keep_days * 86400.0;
    auto out = std::make_shared<GuideData>();
    auto pool = std::make_shared<TextPool>();
    std::vector<uint32_t> moved(g->pool->size(), 0u);
    auto keep = [&](const std::vector<uint32_t>& from, size_t lo, std::vector<uint32_t>& to) {
        to.reserve(from.size() - lo);
        for (size_t i = lo; i < from.size(); i++) {
            uint32_t& id = moved[from[i]];
            if (!id) id = pool->intern(g->pool->get(from[i]));
            to.push_back(id);
        }
    };
    out->pool = pool;
    out->by_name = g->by_name;
    for (const auto& kv : g->by_id) {
        const CompactSchedule& s = *kv.second;
        size_t n = s.size();
        size_t lo = static_cast<size_t>(std::lower_bound(s.starts.begin(), s.starts.end(), cutoff - 86400.0,
                                                         [](int64_t a, double b) { return static_cast<double>(a) < b; }) -
                                        s.starts.begin());
        while (lo < n && static_cast<double>(s.stops[lo]) < cutoff) lo++;
        auto t = std::make_shared<CompactSchedule>();
        t->pool = pool;
        t->starts.assign(s.starts.begin() + static_cast<std::ptrdiff_t>(lo), s.starts.end());
        t->stops.assign(s.stops.begin() + static_cast<std::ptrdiff_t>(lo), s.stops.end());
        keep(s.titles, lo, t->titles);
        if (store_desc)
            keep(s.descs, lo, t->descs);
        else
            t->descs.assign(n - lo, 0u);
        out->add(kv.first, std::move(t));
    }
    pool->finish();
    return out;
}

// ---- where a guide comes from
// ----------------------------------------------------------------------------------------------------- What the guide asks of
// the provider's client: an address the playlist advertises, a guide of its own (a box), or the Xtream xmltv.php.
struct Origin {
    bool has_epg_url = false;              // the client has an epg_url (M3U, boxes, Stalker): no Xtream fallback
    std::function<void()> prepare;         // load the list first so the address is known (may throw; ignored)
    std::function<std::string()> epg_url;  // the address the client knows ("" when none)
    std::function<std::string(std::function<void(int)>)> own_guide;  // a box's own guide as XMLTV ("" when it has none)
    std::string server, username, password;                          // an Xtream account
    HttpTransport* session = nullptr;  // the client's own transport (Xtream's xmltv.php goes through it)
};

class XmltvGuide : public XmltvSource {
public:
    static constexpr double CACHE_TTL = 6 * 3600;
    double cache_ttl = CACHE_TTL;  // how old the guide may get (Settings > Guide data > Update the guide)
    static constexpr int KEEP_PAST_DAYS = 7;
    static constexpr double RUNS_OUT_S = 3 * 3600;
    static constexpr double REFRESH_RETRY_S = 3600;
    static constexpr double MAX_PROG_SECS = 86400;

    Origin origin;
    std::string custom_url;
    std::string cache_path;  // "" for none
    std::function<void(int)> progress_cb;
    HttpTransport* plain = nullptr;  // for a guide at a web address (requests.get)
    Logger log = [](const std::string&, const std::string&) {};
    std::function<void(const std::string&)> note;
    std::function<double()> wall = [] {
        using namespace std::chrono;
        return duration_cast<duration<double>>(system_clock::now().time_since_epoch()).count();
    };
    std::function<double()> mono = [] {
        using namespace std::chrono;
        return duration_cast<duration<double>>(steady_clock::now().time_since_epoch()).count();
    };
    double delay_minutes = 0;

    XmltvGuide(Origin o, std::string custom, std::string cache, HttpTransport* plain_http,
               std::function<void(int)> progress = nullptr)
        : origin(std::move(o)), custom_url(std::move(custom)), cache_path(std::move(cache)), progress_cb(std::move(progress)),
          plain(plain_http) {
        data_ = std::make_shared<const GuideData>();
    }

    // Settings > Guide (what to keep, the extra links); read when a guide loads and when a lookup finds the setting changed.
    void set_trim(int keep_days, bool store_desc, std::string extra_links) {
        std::lock_guard<std::mutex> g(cfg_mx_);
        keep_days_ = keep_days;
        store_desc_ = store_desc;
        extra_ = std::move(extra_links);
    }

    bool is_loaded() const { return loaded_; }
    bool is_loading() {
        if (lock_.try_lock()) {
            lock_.unlock();
            return false;
        }
        return true;
    }

    double now() const { return wall() - delay_minutes * 60; }

    bool runs_out_soon(std::optional<double> at = std::nullopt) {
        std::lock_guard<std::mutex> g(state_mx_);
        if (!ends_at_) return false;
        double t = at ? *at : wall();
        return *ends_at_ - t < RUNS_OUT_S;
    }
    bool stale(std::optional<double> at = std::nullopt) {
        {
            std::lock_guard<std::mutex> g(state_mx_);
            if (last_try_ != 0.0 && mono() - last_try_ < REFRESH_RETRY_S) return false;
        }
        auto age = cache_age();
        return (age && *age > cache_ttl) || runs_out_soon(at);
    }

    void clear_cache() {
        for (const std::string& p : {cache_path, index_path()})
            if (!p.empty() && fsu::exists(p)) fsu::remove(p);
        std::lock_guard<std::mutex> g(lock_);
        swap_data(std::make_shared<const GuideData>());
        loaded_ = false;
        std::lock_guard<std::mutex> s(state_mx_);
        failed_ = false;
        ends_at_.reset();
    }

    // Load the guide if needed; true when data is available.
    bool ensure_loaded(bool force) {
        double t0 = mono();
        bool ok = ensure_loaded_inner(force);
        double took = mono() - t0;
        if (took > 0.4 && note) {
            try {
                note("guide: loaded in " + fmt1(took) + " s (force=" + (force ? "True" : "False") +
                     ", ok=" + (ok ? "True" : "False") + ")");
            } catch (...) {
            }
        }
        if (ok) retrim();
        return ok;
    }
    bool ensure_loaded() override { return ensure_loaded(false); }

    // ---- lookups ----
    std::vector<Json> listings_for(const Json& item, size_t limit = 8) {
        if (!ready()) return {};
        auto g = data();
        const CompactSchedule* s = sched_in(*g, item);
        if (!s || s->size() == 0) return {};
        double t = now();
        size_t n = s->size();
        std::vector<Json> out;
        size_t j = first_start_at_least(*s, t - MAX_PROG_SECS);
        while (j < n && out.size() < limit) {
            if (s->stop(j) > t) out.push_back(entry(*s, j));
            j++;
        }
        return out;
    }
    struct NowFor {
        std::string title;
        double percent;
    };
    std::optional<NowFor> now_for(const Json& item) {
        Json p = current_programme(item);
        if (p.is_null()) return std::nullopt;
        double start = p.get("start_timestamp").number(), stop = p.get("stop_timestamp").number();
        double length = stop - start;
        double pct = length != 0 ? (now() - start) / length * 100 : 0;
        return NowFor{p.get("title").str(), pct};
    }
    Json current_programme(const Json& item) override {
        if (!loaded_) return Json();
        auto g = data();
        const CompactSchedule* s = sched_in(*g, item);
        if (!s || s->size() == 0) return Json();
        double t = now();
        size_t lo = first_start_at_least(*s, t - MAX_PROG_SECS);
        size_t hi = first_start_above(*s, t);
        for (size_t j = lo; j < hi; j++)
            if (s->start(j) <= t && t < s->stop(j)) return entry(*s, j);
        return Json();
    }
    std::vector<Json> programmes_in(const Json& item, double ws, double we) override {
        return programmes_in(item, ws, we, nullptr);
    }
    std::vector<Json> programmes_in(const Json& item, double ws, double we, const std::function<bool(std::string_view)>& keep) {
        if (!loaded_) return {};
        auto g = data();
        const CompactSchedule* s = sched_in(*g, item);
        if (!s || s->size() == 0) return {};
        std::vector<Json> out;
        size_t n = s->size(), j = first_start_at_least(*s, ws - MAX_PROG_SECS);
        while (j < n && s->start(j) < we) {
            if (s->stop(j) > ws && (!keep || keep(s->title(j)))) out.push_back(entry(*s, j));
            j++;
        }
        return out;
    }
    std::vector<Json> past_programmes(const Json& item, int days) {
        if (!ensure_loaded(false)) return {};
        auto g = data();
        const CompactSchedule* s = sched_in(*g, item);
        if (!s || s->size() == 0) return {};
        double t = now(), cutoff = t - days * 86400.0;
        std::vector<Json> out;
        for (size_t i = first_start_at_least(*s, cutoff); i < s->size(); i++)
            if (s->stop(i) <= t && s->start(i) >= cutoff) out.push_back(entry(*s, i));
        std::reverse(out.begin(), out.end());
        return out;
    }
    // Programmes whose title or description holds *query*, airing in [ws, we], across the channel *items*; each carries its
    // channel as "_channel".
    std::vector<Json> search(const std::vector<Json>& items, const std::string& query, double ws, double we, size_t limit = 300) {
        if (!ensure_loaded(false)) return {};
        std::string q = py_lower(py_strip(query));
        if (q.empty()) return {};
        auto g = data();
        std::vector<Json> out;
        std::set<std::string> seen;
        for (const Json& item : items) {
            const CompactSchedule* s = sched_in(*g, item);
            if (!s || s->size() == 0) continue;
            size_t n = s->size(), j = first_start_at_least(*s, ws - MAX_PROG_SECS);
            while (j < n && s->start(j) < we) {
                if (s->stop(j) > ws && (py_lower(std::string(s->title(j))).find(q) != std::string::npos ||
                                        py_lower(std::string(s->desc(j))).find(q) != std::string::npos)) {
                    std::string key =
                        item.get("name").dump() + "\x01" + std::to_string(s->starts[j]) + "\x01" + std::string(s->title(j));
                    if (seen.insert(key).second) {
                        Json e = entry(*s, j);
                        e.set("_channel", item);
                        out.push_back(std::move(e));
                    }
                }
                j++;
            }
        }
        std::stable_sort(out.begin(), out.end(), [](const Json& a, const Json& b) {
            return a.get("start_timestamp").integer() < b.get("start_timestamp").integer();
        });
        if (out.size() > limit) out.resize(limit);
        return out;
    }

    // ---- the XmltvSource Catalog reads ----
    const Schedule* sched_for(const Json& item) override {
        auto g = data();
        const CompactSchedule* s = sched_in(*g, item);
        return s;  // the generation stays held in data_/retired_, so the pointer outlives the call
    }
    Json entry(const Schedule& s, size_t i) override {
        Json e = Json::object();
        e.set("_plain", Json(true));
        e.set("title", Json(std::string(s.title(i))));
        e.set("description", Json(std::string(s.desc(i))));
        e.set("start_timestamp", Json(static_cast<int64_t>(s.start(i))));
        e.set("stop_timestamp", Json(static_cast<int64_t>(s.stop(i))));
        return e;
    }
    double max_prog_secs() override { return MAX_PROG_SECS; }

    // The links to fetch: the playlist's own guide, then Settings > Guide > Extra guide links (TrimmedGuide._effective_url).
    std::string effective_url() {
        std::string base = base_url();
        std::string extra_text;
        {
            std::lock_guard<std::mutex> g(cfg_mx_);
            extra_text = extra_;
        }
        auto extra = split_guide_links(extra_text);
        if (extra.empty()) return base;
        if (base.empty() && !origin.has_epg_url && !origin.server.empty())
            base =
                origin.server + "/xmltv.php?username=" + url_quote(origin.username) + "&password=" + url_quote(origin.password);
        std::string joined;
        for (const auto& u : split_guide_links(base)) joined += (joined.empty() ? "" : " ") + u;
        for (const auto& u : extra)
            if (base.find(u) == std::string::npos) joined += (joined.empty() ? "" : " ") + u;
        return joined;
    }

    // for tests
    bool failed() {
        std::lock_guard<std::mutex> g(state_mx_);
        return failed_;
    }
    std::optional<double> ends_at() {
        std::lock_guard<std::mutex> g(state_mx_);
        return ends_at_;
    }
    double last_try() {
        std::lock_guard<std::mutex> g(state_mx_);
        return last_try_;
    }
    std::string index_path() const { return cache_path.empty() ? "" : cache_path + ".armidx"; }
    std::shared_ptr<const GuideData> snapshot() { return data(); }

private:
    std::mutex lock_;  // XmltvGuide._lock: held for a whole load
    mutable std::mutex state_mx_, data_mx_, cfg_mx_;
    std::atomic<bool> loaded_{false};
    bool failed_ = false;
    std::optional<double> ends_at_;
    double last_try_ = 0.0;
    std::shared_ptr<const GuideData> data_;
    std::deque<std::pair<std::shared_ptr<const GuideData>, double>> retired_;  // generations a Schedule* may still point into
    uint64_t generation_ = 1;
    std::tuple<uint64_t, int, bool> trim_key_{0, 0, false};
    int keep_days_ = 7;
    bool store_desc_ = true;
    std::string extra_;

    static std::string fmt1(double v) {
        char b[32];
        std::snprintf(b, sizeof b, "%.1f", v);
        return b;
    }

    std::shared_ptr<const GuideData> data() const {
        std::lock_guard<std::mutex> g(data_mx_);
        return data_;
    }
    void swap_data(std::shared_ptr<const GuideData> fresh) {
        std::lock_guard<std::mutex> g(data_mx_);
        double t = mono();
        retired_.push_back({std::move(data_), t});
        data_ = std::move(fresh);
        generation_++;
        while (!retired_.empty() && t - retired_.front().second > 10.0) retired_.pop_front();
    }

    const CompactSchedule* sched_in(const GuideData& g, const Json& item) const {
        Json cid_v = item.get("epg_channel_id");
        std::string cid = cid_v.truthy() ? py_lower(py_strip(py_str(cid_v))) : "";
        const CompactSchedule* s = g.find(cid);
        if (!s) {
            auto it = g.by_name.find(normalize_name(py_str(or_(item.get("name"), Json("")))));
            if (it != g.by_name.end()) s = g.find(it->second);
        }
        return s;
    }
    static size_t first_start_at_least(const CompactSchedule& s, double x) {
        return static_cast<size_t>(std::lower_bound(s.starts.begin(), s.starts.end(), x,
                                                    [](int64_t a, double b) { return static_cast<double>(a) < b; }) -
                                   s.starts.begin());
    }
    static size_t first_start_above(const CompactSchedule& s, double x) {
        return static_cast<size_t>(std::upper_bound(s.starts.begin(), s.starts.end(), x,
                                                    [](double b, int64_t a) { return b < static_cast<double>(a); }) -
                                   s.starts.begin());
    }

    bool ready() {
        if (loaded_) return true;
        if (is_loading()) return false;
        return ensure_loaded(false);
    }

public:
    std::optional<double> cache_age() {
        if (cache_path.empty()) return std::nullopt;
        auto m = fsu::mtime(cache_path);
        if (!m) return std::nullopt;
        return wall() - *m;
    }

private:
    std::optional<std::string> read_cache(std::optional<double> max_age = std::nullopt) {
        auto age = cache_age();
        if (!age || (max_age && *age > *max_age)) return std::nullopt;
        std::optional<std::string> d = cache_path.empty() ? std::optional<std::string>("") : fsu::read(cache_path);
        if (!d) return std::nullopt;
        if (d->size() >= 2 && (*d)[0] == '\x1f' && (*d)[1] == '\x8b') {
            try {
                return gunzip_all(*d);
            } catch (const GuideError&) {
                return std::nullopt;
            }
        }
        if (d->empty()) return std::nullopt;
        return d;
    }
    static bool write_atomic(const std::string& path, const std::string& data) {
        std::string tmp = path + ".part";
        if (!fsu::write(tmp, data) || !fsu::replace(tmp, path)) {
            fsu::remove(tmp);
            return false;
        }
        return true;
    }
    void write_cache(const std::string& data) {
        if (cache_path.empty()) return;
        fsu::make_dirs(fsu::parent(cache_path));
        write_atomic(cache_path, (data.size() >= 2 && data[0] == '\x1f' && data[1] == '\x8b') ? data : gzip_bytes(data));
    }
    void write_index(const GuideData& g) {
        std::string p = index_path();
        if (p.empty()) return;
        write_atomic(p, index_blob(g));
    }
    bool load_index() {
        std::string p = index_path();
        if (p.empty() || !fsu::exists(p) || cache_path.empty()) return false;
        auto mi = fsu::mtime(p), mc = fsu::mtime(cache_path);
        if (!mi || !mc || *mi < *mc) return false;
        auto blob = fsu::read(p);
        if (!blob) return false;
        auto g = read_index_blob(*blob);
        if (!g) return false;
        swap_data(std::make_shared<const GuideData>(std::move(*g)));
        return true;
    }
    void note_coverage() {
        auto g = data();
        std::vector<int64_t> ends;
        for (const auto& kv : g->by_id)
            if (kv.second->size()) ends.push_back(kv.second->stops.back());
        std::sort(ends.begin(), ends.end());
        std::lock_guard<std::mutex> s(state_mx_);
        if (ends.empty())
            ends_at_.reset();
        else
            ends_at_ = static_cast<double>(ends[ends.size() / 2]);
    }
    // *data* into the guide and its index on disk - and, for a fresh download (*keep*), the guide itself as the cache
    void parse_and_index(std::string data, bool keep) {
        if (keep) write_cache(data);
        GuideData g = parse_xmltv(std::move(data), KEEP_PAST_DAYS, wall());
        auto sp = std::make_shared<const GuideData>(std::move(g));
        write_index(*sp);
        swap_data(std::move(sp));
    }
    bool load_from_disk() {
        try {
            if (!load_index()) {
                auto data = read_cache();
                if (!data) return false;
                parse_and_index(std::move(*data), false);
            }
        } catch (const std::exception&) {
            return false;
        }
        loaded_ = true;
        {
            std::lock_guard<std::mutex> s(state_mx_);
            failed_ = false;
        }
        note_coverage();
        return true;
    }

    std::string base_url() {
        if (!custom_url.empty()) return custom_url;
        if (origin.has_epg_url) {
            if (origin.prepare) {
                try {
                    origin.prepare();
                } catch (...) {
                }
            }
            return origin.epg_url ? origin.epg_url() : "";
        }
        return "";
    }
    static void raise_for_status(const HttpResponse& r) {
        if (r.status >= 400)
            throw NetError("HTTPError", std::to_string(r.status) + (r.status >= 500 ? " Server Error" : " Client Error"),
                           r.status);
    }
    std::string download() {
        std::string url = effective_url();
        if (url.empty() && origin.own_guide) {
            std::string data = origin.own_guide(progress_cb);
            if (data.empty()) throw std::runtime_error("the box has no programme guide");
            if (progress_cb) progress_cb(100);
            return data;
        }
        auto urls = split_guide_links(url);
        if (urls.size() > 1) return download_many(urls);
        HttpRequest rq;
        HttpTransport* via = plain;
        if (!url.empty()) {
            rq.url = url;
        } else if (origin.has_epg_url)
            throw std::runtime_error("no EPG source for this playlist");
        else {
            if (!origin.session) throw std::runtime_error("this client has no session");
            via = origin.session;
            rq.url = origin.server + "/xmltv.php";
            rq.params = {{"username", origin.username}, {"password", origin.password}};
        }
        if (!via) throw std::runtime_error("no transport");
        rq.connect_timeout = 20;
        rq.read_timeout = 300;
        // Reported when the figure changes, and without a total twice a second (once per chunk was ~2,200 calls for a 140 MB
        // guide).
        long long said = -2;
        double said_at = 0.0;
        if (progress_cb)
            rq.on_data = [&](long long got, long long total) {
                long long pct = total ? std::min<long long>(99, got * 100 / total) : -1;
                double t = mono();
                if (pct != said || (pct < 0 && t - said_at >= 0.5)) {
                    said = pct;
                    said_at = t;
                    progress_cb(static_cast<int>(pct));
                }
            };
        HttpResponse r = via->send(rq);
        raise_for_status(r);
        if (progress_cb) progress_cb(100);
        return std::move(r.body);
    }
    // Several guides as one <tv>; one that fails is left out, all failing is a failure.
    std::string download_many(const std::vector<std::string>& urls) {
        std::vector<std::string> parts;
        for (size_t i = 0; i < urls.size(); i++) {
            try {
                if (!plain) throw std::runtime_error("no transport");
                HttpRequest rq;
                rq.url = urls[i];
                rq.connect_timeout = 20;
                rq.read_timeout = 300;
                HttpResponse r = plain->send(rq);
                raise_for_status(r);
                std::string data = std::move(r.body);
                if (data.size() >= 2 && data[0] == '\x1f' && data[1] == '\x8b') data = gunzip_all(data);
                parts.push_back(tv_body(data));
            } catch (const std::exception& e) {
                log("info",
                    "EPG source " + std::to_string(i + 1) + " of " + std::to_string(urls.size()) + " failed (" + e.what() + ")");
            }
            if (progress_cb) progress_cb(static_cast<int>(std::min<size_t>(99, (i + 1) * 100 / urls.size())));
        }
        if (parts.empty()) throw std::runtime_error("none of the guide sources answered");
        std::string out = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<tv>";
        for (size_t i = 0; i < parts.size(); i++) {
            if (i) out += "\n";
            out += parts[i];
        }
        return out + "</tv>\n";
    }

    bool ensure_loaded_inner(bool force) {
        if (loaded_ && !force) return true;
        std::lock_guard<std::mutex> lk(lock_);
        if (loaded_ && !force) return true;
        {
            std::lock_guard<std::mutex> s(state_mx_);
            if (failed_ && !force) return false;
        }
        auto age = cache_age();
        if (age && !loaded_ && load_from_disk()) {
            if (!force && *age <= cache_ttl && !runs_out_soon()) {
                log("info", "EPG loaded from cache");
                return true;
            }
            if (!force)
                log("info",
                    std::string("EPG on disk is ") + (*age <= cache_ttl ? "running out" : "old") + " - downloading a new one");
        }
        {
            std::lock_guard<std::mutex> s(state_mx_);
            last_try_ = mono();
        }
        std::string data;
        double t_dl = mono();
        try {
            data = download();
        } catch (const std::exception& e) {
            log("info", std::string("EPG download failed (") + e.what() + ")");
            std::lock_guard<std::mutex> s(state_mx_);
            failed_ = !loaded_;
            return loaded_;
        }
        size_t kb = data.size() / 1024;
        double t_parse = mono();
        double dl_secs = t_parse - t_dl;
        try {
            parse_and_index(std::move(data), true);
            if (note) {
                try {
                    note("guide: downloaded " + std::to_string(kb) + " KB in " + fmt1(dl_secs) + " s, read and indexed in " +
                         fmt1(mono() - t_parse) + " s");
                } catch (...) {
                }
            }
            loaded_ = true;
            {
                std::lock_guard<std::mutex> s(state_mx_);
                failed_ = false;
            }
            note_coverage();
            log("info", "EPG loaded from download (" + std::to_string(kb) + " KB)");
        } catch (const std::exception&) {
            std::lock_guard<std::mutex> s(state_mx_);
            failed_ = !loaded_;
        }
        return loaded_;
    }
    // Settings > Guide changed, or a new guide came in: cut it down again
    void retrim() {
        int keep;
        bool desc;
        {
            std::lock_guard<std::mutex> g(cfg_mx_);
            keep = keep_days_;
            desc = store_desc_;
        }
        std::shared_ptr<const GuideData> cur;
        uint64_t gen;
        {
            std::lock_guard<std::mutex> g(data_mx_);
            cur = data_;
            gen = generation_;
        }
        if (trim_key_ == std::make_tuple(gen, keep, desc)) return;
        auto cut = trim_guide(cur, keep, desc, wall());
        if (cut != cur) swap_data(cut);
        std::lock_guard<std::mutex> g(data_mx_);
        trim_key_ = std::make_tuple(generation_, keep, desc);
    }
};

}  // namespace arm::epg
