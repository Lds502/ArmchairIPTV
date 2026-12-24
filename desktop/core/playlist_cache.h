// CachedClient of playlistcache.py: a saved copy of a source's lists (one gzip file each), so the app opens from disk instead of
// waiting on the provider. It stands in for the provider's client; everything it does not keep goes to the real client untouched.
#pragma once
#include <memory>
#include <cstdio>
#include <chrono>
#include <condition_variable>
#include <atomic>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include "catalog.h"
#include "packed_rows.h"
#include "clients.h"
#include "gz.h"
#include "list_cache.h"

namespace arm {

namespace plc {
constexpr double DEFAULT_TTL = 6 * 3600;
constexpr int VERSION = 1;
inline const char* const ALL = "all";
struct ListSpec {
    const char* method;
    bool streams;
    const char* label;
};
inline const ListSpec LISTS[] = {{"live_categories", false, "TV groups"},     {"live_streams", true, "TV channels"},
                                 {"vod_categories", false, "Movie groups"},   {"vod_streams", true, "Movies"},
                                 {"series_categories", false, "Show groups"}, {"series_list", true, "Shows"}};
inline const std::set<std::string> VOD_KEEP = {"stream_id",
                                               "series_id",
                                               "name",
                                               "stream_icon",
                                               "cover",
                                               "rating",
                                               "year",
                                               "releaseDate",
                                               "release_date",
                                               "plot",
                                               "container_extension",
                                               "cast",
                                               "director",
                                               "genre",
                                               "backdrop_path",
                                               "episode_run_time",
                                               "category_id",
                                               "category_ids",
                                               "added",
                                               "tmdb",
                                               "tmdb_id",
                                               "num"};

// One folder per playlist; the address and user are part of its name, so pointing the playlist elsewhere starts a fresh copy.
inline std::string source_folder(const std::string& root, const std::string& pid, const std::string& server,
                                 const std::string& username) {
    std::string fp = sha1_hex(server + "|" + username).substr(0, 8);
    std::string safe;
    size_t n = 0;
    for (char32_t c : to_cps(pid)) {
        if (n++ >= 40) break;
        safe += from_cps({py_isalnum_cp(c) || c == '-' || c == '_' ? c : U'_'});
    }
    if (safe.empty()) safe = "playlist";
    return root + "/" + safe + "-" + fp;
}

// Film and show rows cut down to what the screens read; channels stay whole.
inline Json slim_row(const Json& r) {
    if (!r.is_object()) return r;
    Json o = Json::object();
    for (const auto& kv : r.members())
        if (VOD_KEEP.count(kv.first)) o.set(kv.first, kv.second);
    return o;
}
// The lists that are kept packed: every film and every show (the long ones).
inline bool packable(const std::string& key) {
    return key == "vod_streams:all" || key == "series_list:all";
}
inline Json slim(const std::string& method, const Json& rows) {
    if (method != "vod_streams" && method != "series_list") return rows;
    Json out = Json::array();
    for (size_t i = 0; i < rows.size(); i++) {
        const Json r = rows.at(i);
        if (!r.is_object()) {
            out.push(r);
            continue;
        }
        Json o = Json::object();
        for (const auto& kv : r.members())
            if (VOD_KEEP.count(kv.first)) o.set(kv.first, kv.second);
        out.push(o);
    }
    return out;
}
}  // namespace plc

class CachedClient : public Client, public SavedLists {
public:
    std::function<double()> now = [] {
        using namespace std::chrono;
        return duration_cast<duration<double>>(system_clock::now().time_since_epoch()).count();
    };
    std::function<void(const std::string&)> log;

    CachedClient(Client& inner, std::string folder, double ttl = plc::DEFAULT_TTL)
        : inner_(inner), folder_(std::move(folder)), ttl_(ttl) {}

    // ---- what is kept ----------------------------------------------------------------------------------------------
    Json live_categories() override { return categories("live_categories"); }
    Json vod_categories() override { return categories("vod_categories"); }
    Json series_categories() override { return categories("series_categories"); }
    Json live_streams(const Json& c) override { return streams("live_streams", c); }
    Json vod_streams(const Json& c) override { return streams("vod_streams", c); }
    Json series_list(const Json& c) override { return streams("series_list", c); }

    // The full saved list; [] when there is no copy yet.
    Json shared(const std::string& method) override {
        auto hit = read(method + ":" + plc::ALL);
        return hit ? rows_of(*hit) : Json::array();
    }
    // The same list as compact text, read a row at a time (nothing when the list is not kept packed or there is no copy).
    std::shared_ptr<const PackedRows> packed(const std::string& method) override {
        auto hit = read(method + ":" + plc::ALL);
        return hit ? hit->pk : nullptr;
    }

    bool keep_packed = false;  // also keep each long list packed in a file of its own (the application sets this)
    std::function<void(const std::string&)> note;  // slow reads are said here
    bool has_copy() {
        for (const auto& l : plc::LISTS)
            if (read(l.streams ? std::string(l.method) + ":" + plc::ALL : std::string(l.method))) return true;
        return false;
    }
    std::vector<std::string> steps() const {
        std::vector<std::string> v;
        for (const auto& l : plc::LISTS) v.push_back(l.label);
        return v;
    }

    // Fetches whatever is missing or older than the limit (everything with force) and saves it. Returns how many lists were
    // renewed; one run at a time.
    int refresh(bool force = false, std::function<void(int, int, const std::string&)> progress = nullptr,
                std::function<bool()> cancel = nullptr) {
        {
            std::lock_guard<std::recursive_mutex> g(lock_);
            if (busy_) return 0;
            busy_ = true;
        }
        int renewed = 0;
        const int total = static_cast<int>(sizeof plc::LISTS / sizeof plc::LISTS[0]);
        try {
            for (int i = 0; i < total; i++) {
                const auto& l = plc::LISTS[i];
                if (cancel && cancel()) break;
                if (progress) progress(i, total, l.label);
                std::string method = l.method;
                std::string key = l.streams ? method + ":" + plc::ALL : method;
                if (!force && !stale(read(key))) continue;
                Json rows;
                try {
                    rows = call(method, l.streams ? (method == "live_streams" ? Json() : Json("")) : Json(), l.streams);
                } catch (const std::exception& e) {
                    say("saved playlist: " + method + " not renewed (" + exc_name(e) + ": " + e.what() + ")");
                    continue;
                }
                if (rows.is_array() && rows.truthy()) {
                    write(key, rows);
                    renewed++;
                    say("saved playlist: " + method + " " + std::to_string(rows.size()) + " rows");
                }
            }
            if (progress) progress(total, total, "");
        } catch (...) {
            std::lock_guard<std::recursive_mutex> g(lock_);
            busy_ = false;
            throw;
        }
        {
            std::lock_guard<std::recursive_mutex> g(lock_);
            busy_ = false;
        }
        return renewed;
    }

    std::thread refresh_in_background(bool force = false, double delay = 3.0, std::function<void(int)> done = nullptr) {
        return std::thread([this, force, delay, done] {
            {
                std::unique_lock<std::mutex> g(stop_mx_);
                if (stop_cv_.wait_for(g, std::chrono::duration<double>(delay), [this] { return stopped_; })) return;
            }
            try {
                int n = refresh(force, nullptr, [this] { return stopped(); });
                if (done && !stopped()) done(n);
            } catch (...) {
            }  // an unreadable saved file ends this run, as the thread dying does in Python
        });
    }

    // Ends a background refresh at its next step; the caller joins its thread.
    void stop() {
        {
            std::lock_guard<std::mutex> g(stop_mx_);
            stopped_ = true;
        }
        stop_cv_.notify_all();
    }

    void forget() {
        {
            std::lock_guard<std::recursive_mutex> g(lock_);
            mem_.clear();
        }
        std::error_code ec;
        if (!std::filesystem::is_directory(folder_, ec)) return;
        std::vector<std::filesystem::path> gone;
        for (auto it = std::filesystem::directory_iterator(folder_, ec); !ec && it != std::filesystem::directory_iterator();
             it.increment(ec)) {
            std::string n = it->path().filename().string();
            if (ends_with(n, ".json.gz") || ends_with(n, ".json.gz.pk")) gone.push_back(it->path());
        }
        for (const auto& p : gone) std::filesystem::remove(p, ec);
    }

    // ---- everything else is the real client's -----------------------------------------------------------------------
    Json authenticate() override { return inner_.authenticate(); }
    Json account_info() override { return inner_.account_info(); }
    void clear_list_cache() override { inner_.clear_list_cache(); }
    std::string xmltv() override { return inner_.xmltv(); }
    std::string server_address() const override { return inner_.server_address(); }
    Json vod_info(const Json& id) override { return inner_.vod_info(id); }
    Json series_info(const Json& id) override { return inner_.series_info(id); }
    std::string live_url(const Json& id, const std::string& fmt = "") override { return inner_.live_url(id, fmt); }
    std::string vod_url(const Json& id, const Json& ext) override { return inner_.vod_url(id, ext); }
    std::string episode_url(const Json& id, const Json& ext) override { return inner_.episode_url(id, ext); }
    void refetch_after(double when) override { inner_.refetch_after(when); }
    Json short_epg(const Json& id, int limit) override { return inner_.short_epg(id, limit); }
    Json epg_table(const Json& id) override { return inner_.epg_table(id); }
    std::vector<std::string> timeshift_urls(const Json& id, const NaiveTime& start, long long minutes) override {
        return inner_.timeshift_urls(id, start, minutes);
    }

private:
    struct Hit {
        double t;
        Json rows;
        std::shared_ptr<const PackedRows> pk;
    };
    static Json rows_of(const Hit& h) { return h.pk ? h.pk->all() : h.rows; }
    Client& inner_;
    std::string folder_;
    double ttl_;
    std::map<std::string, Hit> mem_;
    std::recursive_mutex lock_;
    std::mutex load_mx_;
    std::map<std::string, std::unique_ptr<std::mutex>> load_locks_;
    std::mutex& load_mutex(const std::string& key) {
        std::lock_guard<std::mutex> g(load_mx_);
        auto& m = load_locks_[key];
        if (!m) m = std::make_unique<std::mutex>();
        return *m;
    }
    // the packed list kept beside its file: what that file was when the packed copy was made
    std::string pack_tag(const std::string& key) const {
        std::error_code ec;
        std::string f = file_of(key);
        auto sz = std::filesystem::file_size(f, ec);
        if (ec) return "";
        auto mt = std::filesystem::last_write_time(f, ec);
        if (ec) return "";
        return "v" + std::to_string(plc::VERSION) + ":" + std::to_string(sz) + ":" +
               std::to_string(mt.time_since_epoch().count());
    }
    void save_pack(const std::string& key, const Hit& h) const {
        if (!keep_packed || !h.pk) return;
        std::string tag = pack_tag(key);
        if (!tag.empty()) h.pk->save(file_of(key) + ".pk", tag, h.t);
    }
    bool busy_ = false;
    std::mutex stop_mx_;
    std::condition_variable stop_cv_;
    bool stopped_ = false;
    bool stopped() {
        std::lock_guard<std::mutex> g(stop_mx_);
        return stopped_;
    }

    static std::string exc_name(const std::exception& e) {
        if (auto* n = dynamic_cast<const NetError*>(&e)) return n->kind;
        if (dynamic_cast<const ParseError*>(&e)) return "ValueError";
        return "Exception";
    }
    Json call(const std::string& method, const Json& arg, bool streams) {
        if (!streams) {
            if (method == "live_categories") return inner_.live_categories();
            if (method == "vod_categories") return inner_.vod_categories();
            return inner_.series_categories();
        }
        if (method == "live_streams") return inner_.live_streams(arg);
        if (method == "vod_streams") return inner_.vod_streams(arg);
        return inner_.series_list(arg);
    }
    void say(const std::string& t) {
        if (log) {
            try {
                log(t);
            } catch (...) {
            }
        }
    }

    std::string file_of(const std::string& key) const {
        auto colon = key.find(':');
        bool all = key.size() >= 4 && key.compare(key.size() - 4, 4, ":all") == 0;
        if (all || colon == std::string::npos) {
            std::string k = key;
            for (auto& c : k)
                if (c == ':') c = '-';
            return folder_ + "/" + k + ".json.gz";
        }
        return folder_ + "/" + key.substr(0, colon) + "-" + sha1_hex(key.substr(colon + 1)).substr(0, 12) + ".json.gz";
    }
    static std::string method_of(const std::string& key) { return key.substr(0, key.find(':')); }

    std::optional<Hit> read(const std::string& key) {
        {
            std::lock_guard<std::recursive_mutex> g(lock_);
            auto it = mem_.find(key);
            if (it != mem_.end()) return it->second;
        }
        std::lock_guard<std::mutex> loading(load_mutex(
            key));  // one thread reads a list from disk; another asking for it meanwhile waits for that, not for a second copy
        {
            std::lock_guard<std::recursive_mutex> g(lock_);
            auto it = mem_.find(key);
            if (it != mem_.end()) return it->second;
        }
        auto t0 = std::chrono::steady_clock::now();
        if (keep_packed && plc::packable(key)) {  // the packed copy made last time, when the file has not changed since
            std::string tag = pack_tag(key);
            double st = 0;
            if (!tag.empty())
                if (auto pk = PackedRows::load(file_of(key) + ".pk", tag, &st)) {
                    Hit h{st, Json(), pk};
                    {
                        std::lock_guard<std::recursive_mutex> g(lock_);
                        mem_[key] = h;
                    }
                    double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                    if (note && took >= 1.0) {
                        char b[96];
                        std::snprintf(b, sizeof b, "saved list %s: packed copy read in %.1f s", key.c_str(), took);
                        note(b);
                    }
                    return h;
                }
        }
        auto raw = fsu::read(file_of(key));
        if (!raw) return std::nullopt;
        auto text = gz::decompress(*raw);
        if (!text || !utf8_valid(*text)) return std::nullopt;
        auto d = Json::parse(*text);
        if (!d) return std::nullopt;
        if (!d->is_object()) throw std::runtime_error("AttributeError: not a dict");
        const Json v = d->get("v"), rows = d->get("rows"), t = d->get("t");
        if (!py_eq(v, Json(plc::VERSION)) || !rows.is_array() || !rows.truthy()) return std::nullopt;
        double stamp = 0;
        if (t.truthy()) {
            if (t.is_array() || t.is_object()) throw std::runtime_error("TypeError: float() argument");
            auto f = py_float(t);
            if (!f) return std::nullopt;  // a ValueError: not a usable copy
            stamp = *f;
        }
        Hit h = make_hit(key, stamp, rows);
        {
            std::lock_guard<std::recursive_mutex> g(lock_);
            mem_[key] = h;
        }
        save_pack(key, h);
        double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        if (note && took >= 1.0) {
            char b[96];
            std::snprintf(b, sizeof b, "saved list %s: read from disk in %.1f s (%zu rows)", key.c_str(), took, rows.size());
            note(b);
        }
        return h;
    }

    // What is kept in memory for a list: the long ones (every film, every show) as compact text, the rest as values.
    static Hit make_hit(const std::string& key, double stamp, const Json& rows) {
        if (plc::packable(key)) {
            PackedRows::Builder b;
            for (size_t i = 0; i < rows.size(); i++) b.add(plc::slim_row(rows.at(i)));
            return Hit{stamp, Json(), b.done()};
        }
        return Hit{stamp, plc::slim(method_of(key), rows), nullptr};
    }
    void write(const std::string& key, const Json& rows_in) {
        double stamp = now();
        Hit h = make_hit(key, stamp, rows_in);
        std::string text;
        {
            Json head = Json::object();
            head.set("v", Json(plc::VERSION));
            head.set("t", Json(stamp));
            text = head.dump(true);
            text.back() = ',';
            text += "\"rows\":[";
            size_t n = h.pk ? h.pk->size() : h.rows.size();
            for (size_t i = 0; i < n; i++) {
                if (i) text += ',';
                text += (h.pk ? h.pk->at(i) : h.rows.at(i)).dump(true);
            }
            text += "]}";
        }
        {
            std::lock_guard<std::recursive_mutex> g(lock_);
            mem_[key] = h;
        }
        inner_.release_lists();
        std::string path = file_of(key);
        std::string tmp = path + "." + std::to_string(std::hash<std::thread::id>()(std::this_thread::get_id())) + ".tmp";
        if (!fsu::make_dirs(folder_) || !fsu::write(tmp, gz::compress(text)) || !fsu::replace(tmp, path)) {
            fsu::remove(tmp);
            say("saved playlist: could not keep " + key);
        } else
            save_pack(key, h);
    }

    bool stale(const std::optional<Hit>& hit) { return !hit || now() - hit->t > ttl_ || hit->t > now() + 300; }

    Json categories(const std::string& method) {
        if (auto hit = read(method)) return rows_of(*hit);
        Json rows = call(method, Json(), false);
        if (rows.is_array() && rows.truthy()) {
            write(method, rows);
            return rows;
        }
        return rows;
    }

    Json streams(const std::string& method, const Json& category) {
        std::string cid = (category.is_null() || py_eq(category, Json(""))) ? "" : py_str(category);
        auto everything = read(method + ":" + plc::ALL);
        if (cid.empty()) {
            if (everything) return rows_of(*everything);
            Json rows = call(method, category, true);
            if (rows.is_array() && rows.truthy()) {
                write(method + ":" + plc::ALL, rows);
                return rows;
            }
            return rows;
        }
        if (everything) {
            Json part = Json::array();
            if (everything->pk) {
                for (size_t i : everything->pk->in_category(cid)) part.push(everything->pk->at(i));
            } else
                for (size_t i = 0; i < everything->rows.size(); i++) {
                    const Json r = everything->rows.at(i);
                    if (r.is_object() && py_str(r.get("category_id")) == cid) part.push(r);
                }
            if (part.size()) return part;
        }
        auto own = read(method + ":" + cid);
        if (own && !stale(own)) return rows_of(*own);
        Json rows;
        try {
            rows = call(method, category, true);
        } catch (const std::exception&) {
            if (own) return rows_of(*own);
            throw;
        }
        if (rows.is_array() && rows.truthy()) {
            write(method + ":" + cid, rows);
            return rows;
        }
        return own && !rows.truthy() ? rows_of(*own) : rows;
    }
};

}  // namespace arm
