// ListCache of dopeiptv's providers/client.py: the short in-memory list cache a provider client keeps, with its on-disk copy per
// playlist (one file per list), so a provider that is down still shows the last lineup.
#pragma once
#include <functional>
#include <map>
#include <mutex>
#include <thread>
#include "catalog_logic.h"
#include "fsutil.h"
#include "http.h"
#include "sha1.h"

namespace arm {

using Logger = std::function<void(const std::string& level, const std::string& message)>;

// bytes -> text as Python's errors="replace" does: each bad stretch becomes one U+FFFD
inline std::string utf8_replace(const std::string& bytes) {
    std::string valid;
    for (size_t i = 0; i < bytes.size();) {
        size_t n = utf8_prefix(bytes, i);
        if (n > 0 && utf8_complete(bytes, i, n))
            valid.append(bytes, i, n);
        else
            valid += "\xEF\xBF\xBD";
        i += n > 0 ? n : 1;
    }
    return valid;
}
inline bool utf8_valid(std::string_view bytes) {
    for (size_t i = 0; i < bytes.size();) {
        size_t n = utf8_prefix(bytes, i);
        if (!(n > 0 && utf8_complete(bytes, i, n))) return false;
        i += n;
    }
    return true;
}
// A reply's text in the charset the server declared (what requests' r.text gives): Latin-1, Windows-1252 and ASCII are known; any
// other is read as UTF-8.
inline std::string decode_charset(const std::string& body, const std::string& encoding) {
    std::string e;
    for (char c : encoding)
        if (c != '-' && c != '_') e += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    bool latin = e == "iso88591" || e == "latin1" || e == "l1" || e == "latin" || e == "8859" || e == "cp819";
    bool cp1252 = e == "windows1252" || e == "cp1252";
    if (latin || cp1252) {
        static const char32_t hi[32] = {0x20AC, 0xFFFD, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
                                        0x2039, 0x0152, 0xFFFD, 0x017D, 0xFFFD, 0xFFFD, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022,
                                        0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0xFFFD, 0x017E, 0x0178};
        std::vector<char32_t> v;
        for (unsigned char c : body) v.push_back(cp1252 && c >= 0x80 && c < 0xA0 ? hi[c - 0x80] : c);
        return from_cps(v);
    }
    return utf8_replace(body);
}

// requests' r.json(): the text in the declared charset (else UTF-8, a BOM allowed), parsed as JSON; nothing when it is not.
inline std::optional<Json> reply_json(const HttpResponse& r) {
    if (r.encoding == "utf-8" && utf8_valid(r.body)) return Json::parse(r.body);
    std::string text;
    if (!r.encoding.empty())
        text = decode_charset(r.body, r.encoding);
    else {
        std::string_view b = r.body;
        if (b.substr(0, 3) == "\xEF\xBB\xBF") b.remove_prefix(3);
        return utf8_valid(b) ? Json::parse(b) : std::nullopt;
    }
    return Json::parse(text);
}

class ListCache {
public:
    static constexpr double LIST_CACHE_SECS = 300;
    static constexpr double SINGLE_FILE_KEEP_SECS = 14 * 86400.0;
    using Key = std::vector<Json>;
    struct Reply {
        bool set = false;
        HttpResponse resp;
    };  // the reply behind the list being fetched: its bytes go to disk as they came

    std::string log_name = "list";
    std::string server;
    Logger log = [](const std::string&, const std::string&) {};
    std::function<double()> wall = [] {
        using namespace std::chrono;
        return duration_cast<duration<double>>(system_clock::now().time_since_epoch()).count();
    };
    std::function<double()> mono = [] {
        using namespace std::chrono;
        return duration_cast<duration<double>>(steady_clock::now().time_since_epoch()).count();
    };

    explicit ListCache(std::optional<std::string> cache_path = std::nullopt)
        : cache_path_(std::move(cache_path)), disk_loaded_(!cache_path_) {}
    virtual ~ListCache() = default;

    // Make the next call of every list re-fetch it (Refresh). The lists in memory stay as the last resort.
    void clear_list_cache() {
        std::lock_guard<std::mutex> g(lock_);
        refetch_after_ = wall();
    }
    double refetch_after() {
        std::lock_guard<std::mutex> g(lock_);
        return refetch_after_;
    }
    void set_refetch_after(double t) {
        std::lock_guard<std::mutex> g(lock_);
        refetch_after_ = t;
    }

    // Drops from memory every list whose copy is on disk; the next call reads it from there.
    void release_saved_lists() {
        std::lock_guard<std::mutex> g(lock_);
        for (auto it = order_.begin(); it != order_.end();) {
            auto path = list_file(mem_.at(*it).key);
            if (path && fsu::exists(*path)) {
                mem_.erase(*it);
                it = order_.erase(it);
            } else
                ++it;
        }
    }

protected:
    // Serve key from the short list cache, else fetch and store. On a network failure a stale copy (older than the TTL, or the
    // previous session's disk copy) is served when one exists.
    Json cached_list(const Key& key, const std::function<Json(Reply&)>& fetch) {
        double now = wall();
        double fresh_after;
        std::optional<Entry> hit;
        {
            std::lock_guard<std::mutex> g(lock_);
            fresh_after = std::max(now - LIST_CACHE_SECS, refetch_after_);
            hit = mem_get(key);
        }
        if (!hit) hit = disk_hit(key, fresh_after);
        if (hit && hit->t > fresh_after) return hit->data;
        Reply reply;
        Json data;
        bool truthy = false;
        try {
            Json got = fetch(reply);
            truthy = got.truthy();
            data = truthy ? got : Json::array();
        } catch (const NetError& e) {
            std::optional<Entry> stale;
            {
                std::lock_guard<std::mutex> g(lock_);
                stale = mem_get(key);
            }
            if (!stale) stale = disk_hit(key, std::nullopt);
            if (!stale) {
                std::lock_guard<std::mutex> g(lock_);
                load_disk_lists();
                stale = mem_get(key);
            }
            if (stale) {
                char b[64];
                std::snprintf(b, sizeof b, "%.0f", (now - stale->t) / 60);
                log("warning", log_name + " " + py_str(key[0]) + " @ " + server +
                                   ": network failure - serving the cached list from " + b + " min ago instead");
                return stale->data;
            }
            throw;
        }
        {
            std::lock_guard<std::mutex> g(lock_);
            mem_put(key, Entry{now, data, {}});
        }
        save_list(key, now, reply_body(data, reply, truthy));
        return data;
    }

protected:
    struct Entry {
        double t = 0;
        Json data;
        Key key;
    };
    // memory entries in the order they first arrived (a Python dict keeps a key's place when its value is replaced)
    void mem_put(const Key& key, Entry e) {
        std::string k = key_text(key);
        e.key = key;
        if (mem_.find(k) == mem_.end()) order_.push_back(k);
        mem_[k] = std::move(e);
    }
    // The first row (a copy) in the lists in memory whose key starts with one of *kinds*, in the order the lists arrived, for
    // which *match* holds.
    Json find_row(const std::vector<std::string>& kinds, const std::function<bool(const Json&)>& match) {
        std::lock_guard<std::mutex> g(lock_);
        for (const auto& k : order_) {
            const Entry& e = mem_.at(k);
            if (e.key.empty() || !e.key[0].is_string()) continue;
            bool want = false;
            for (const auto& kind : kinds)
                if (e.key[0].str() == kind) {
                    want = true;
                    break;
                }
            if (!want || !e.data.is_array()) continue;
            for (const auto& row : e.data.items())
                if (match(row)) return row;
        }
        return Json();
    }

private:
    static std::string key_text(const Key& key) {
        std::string s;
        for (const auto& p : key) s += py_repr(p) + "\x1e";
        return s;
    }
    std::optional<Entry> mem_get(const Key& key) {
        auto it = mem_.find(key_text(key));
        return it == mem_.end() ? std::nullopt : std::optional<Entry>(it->second);
    }

    // (under the lock) the single file of every list that older versions wrote, merged in as stale entries.
    void load_disk_lists() {
        if (disk_loaded_ || !cache_path_) return;
        disk_loaded_ = true;
        auto body = fsu::read(*cache_path_);
        if (!body) return;
        auto raw = utf8_valid(*body) ? Json::parse(*body) : std::nullopt;
        if (!raw || !raw->is_object()) {
            log("warning", log_name + " list cache: could not read " + *cache_path_);
            return;
        }
        for (const auto& kv : raw->members()) {
            // key text: parts joined by \x1f, "" meaning None
            Key key;
            size_t pos = 0;
            while (true) {
                size_t q = kv.first.find('\x1f', pos);
                std::string part = kv.first.substr(pos, q == std::string::npos ? std::string::npos : q - pos);
                key.push_back(part.empty() ? Json() : Json(part));
                if (q == std::string::npos) break;
                pos = q + 1;
            }
            const Json& v = kv.second;
            if (!v.is_array() || v.size() != 2) {
                log("warning", log_name + " list cache: could not read " + *cache_path_);
                return;
            }
            if (!mem_.count(key_text(key))) mem_put(key, Entry{v.at(0).number(), v.at(1), {}});
        }
        log("info", log_name + " list cache: loaded " + std::to_string(raw->size()) + " lists from disk");
    }

    // One file per list: <cache_path minus .json>.d/<sha1 of the key>[:24].json
    std::optional<std::string> list_file(const Key& key) const {
        if (!cache_path_) return std::nullopt;
        std::string base = *cache_path_;
        if (ends_with(base, ".json")) base.resize(base.size() - 5);
        std::string name;
        for (size_t i = 0; i < key.size(); i++) {
            if (i) name += '\x1f';
            if (!key[i].is_null()) name += py_str(key[i]);
        }
        return base + ".d/" + sha1_hex(name).substr(0, 24) + ".json";
    }

    // key's disk copy as a cache entry, read only when it will be used: written after fresh_after (none: whatever its age).
protected:
    std::optional<Entry> disk_hit(const Key& key, std::optional<double> fresh_after) {
        auto path = list_file(key);
        if (!path) return std::nullopt;
        auto t = fsu::mtime(*path);
        if (!t) return std::nullopt;
        if (fresh_after && *t < *fresh_after) return std::nullopt;
        auto body = fsu::read(*path);
        if (!body) return std::nullopt;
        Json data;
        auto parsed = utf8_valid(*body) ? Json::parse(*body) : std::nullopt;
        if (!parsed) {
            log("warning", log_name + " list cache: could not read " + *path);
            return std::nullopt;
        }
        data = parsed->truthy() ? *parsed : Json::array();
        std::lock_guard<std::mutex> g(lock_);
        auto it = mem_.find(key_text(key));
        if (it == mem_.end() || it->second.t < *t) mem_put(key, Entry{*t, data, {}});
        return mem_[key_text(key)];
    }

    // Keep one list's reply on disk, as it came: whole or not at all; the file's time is the fetch's.
    void save_list(const Key& key, double t, const std::string& body) {
        auto path = list_file(key);
        if (!path) return;
        std::string tmp =
            *path + "." + std::to_string(std::hash<std::thread::id>()(std::this_thread::get_id()) % 100000) + ".part";
        fsu::make_dirs(fsu::parent(*path));
        bool ok = fsu::write(tmp, body) && fsu::set_mtime(tmp, t) && fsu::replace(tmp, *path);
        if (ok) retire_single_file();
        fsu::remove(tmp);  // never leave a crumb if the write or replace failed
        if (!ok) log("warning", log_name + " list cache: could not write " + *path);
    }

private:
    // The single file of all lists that older versions wrote is deleted once it is this old.
    void retire_single_file() {
        if (!cache_path_ || single_checked_) return;
        single_checked_ = true;
        auto t = fsu::mtime(*cache_path_);
        if (t && wall() - *t > SINGLE_FILE_KEEP_SECS) {
            fsu::remove(*cache_path_);
            log("info", log_name + " list cache: removed the old single file " + *cache_path_);
        }
    }

    // The bytes of the reply the list was parsed from, as the provider sent them unless read in a declared non-UTF-8 charset;
    // else the data encoded.
    static std::string reply_body(const Json& data, Reply& reply, bool same) {
        if (reply.set && same) {
            std::string enc;
            for (char c : reply.resp.encoding)
                if (c != '-' && c != '_') enc += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (enc.empty() || enc == "utf8" || enc == "utf8sig") return std::move(reply.resp.body);
            return decode_charset(reply.resp.body, reply.resp.encoding);
        }
        return data.dump();
    }

    std::optional<std::string> cache_path_;
    bool disk_loaded_;
    bool single_checked_ = false;
    double refetch_after_ = 0.0;
    std::mutex lock_;
    std::map<std::string, Entry> mem_;
    std::vector<std::string> order_;
};

}  // namespace arm
