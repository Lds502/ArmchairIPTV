// The guide's helpers from Armchair's backend.py: EpgFetcher (a few workers, latest request first), ArtCache (posters on disk)
// and check_guide_link (does this link answer with XMLTV?).
#pragma once
#include <chrono>
#include <zlib.h>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>
#include "catalog_logic.h"
#include "fsutil.h"
#include "http.h"
#include "sha1.h"

namespace arm {

// A few worker threads answering "what's on" for the channels the grid has drawn. The latest request goes first: scrolling fast
// asks for hundreds of rows and the ones still on screen are the last asked for. A job that throws gives V{} to done().
template <class K, class V> class EpgFetcher {
public:
    static constexpr size_t MAX_QUEUE = 200;
    using Fn = std::function<V(const K&)>;
    using Done = std::function<void(const K&, const V&)>;

    EpgFetcher(Fn fn, Done done, int workers = 3) : fn_(std::move(fn)), done_(std::move(done)) {
        for (int i = 0; i < workers; i++) threads_.emplace_back([this] { run(); });
    }
    ~EpgFetcher() {
        close();
        for (auto& t : threads_)
            if (t.joinable()) t.join();
    }
    EpgFetcher(const EpgFetcher&) = delete;
    EpgFetcher& operator=(const EpgFetcher&) = delete;

    void request(const K& sid) {
        std::lock_guard<std::mutex> g(mx_);
        if (pending_.count(sid)) return;
        pending_.insert(sid);
        q_.push_back(sid);
        while (q_.size() > MAX_QUEUE) {
            pending_.erase(q_.front());
            q_.pop_front();
        }
        cv_.notify_one();
    }
    void close() {
        {
            std::lock_guard<std::mutex> g(mx_);
            stop_ = true;
        }
        cv_.notify_all();
    }
    size_t queued() {
        std::lock_guard<std::mutex> g(mx_);
        return q_.size();
    }
    bool idle() {
        std::lock_guard<std::mutex> g(mx_);
        return pending_.empty();
    }

private:
    Fn fn_;
    Done done_;
    std::deque<K> q_;
    std::set<K> pending_;
    std::mutex mx_;
    std::condition_variable cv_;
    bool stop_ = false;
    std::vector<std::thread> threads_;

    void run() {
        for (;;) {
            K sid;
            {
                std::unique_lock<std::mutex> lk(mx_);
                cv_.wait(lk, [&] { return !q_.empty() || stop_; });
                if (stop_) return;
                sid = q_.back();
                q_.pop_back();
            }
            V info{};
            try {
                info = fn_(sid);
            } catch (...) {
                info = V{};
            }
            {
                std::lock_guard<std::mutex> g(mx_);
                pending_.erase(sid);
            }
            try {
                done_(sid, info);
            } catch (...) {
            }
        }
    }
};

// A failure of a fetch with the name and text Python would show ("ValueError: not a usable image").
struct FetchError : std::runtime_error {
    std::string name;
    FetchError(std::string n, const std::string& msg) : std::runtime_error(msg), name(std::move(n)) {}
};

// Posters and backdrops on disk, fetched by several threads at once (newest request first). local() answers at once; request()
// fills the cache and calls done(url, kind, path) when a file lands.
class ArtCache {
public:
    using Done = std::function<void(const std::string& url, const std::string& kind, const std::string& path)>;
    using Fetch = std::function<std::string(const std::string& url)>;
    using Log = std::function<void(const std::string&)>;
    static constexpr size_t MAX_BYTES = 8000000;

    ArtCache(std::string folder, Done done = nullptr, int workers = 12, Fetch fetch = nullptr, Log log = nullptr,
             HttpTransport* http = nullptr)
        : folder_(std::move(folder)), log_(std::move(log)), done_(std::move(done)), http_(http),
          fetch_(fetch ? std::move(fetch) : Fetch([this](const std::string& u) { return http_get(u); })),
          fetcher_([this](const Key& k) { return get(k); }, [this](const Key& k, const std::string& path) { finished(k, path); },
                   workers) {}

    // where the file for this artwork is (or will be): a backdrop's size is part of its name, so files fetched at an older size
    // are not reused
    std::string path(const std::string& url, const std::string& kind) const {
        std::string h = sha1_hex(kind + "|" + url + (kind == "backdrop" ? "|w1280" : "")).substr(0, 24);
        return (std::filesystem::path(folder_) / (h + ".img")).string();
    }
    std::string local(const std::string& url, const std::string& kind = "poster") const {
        std::string p = path(url, kind);
        std::error_code ec;
        auto sz = std::filesystem::file_size(p, ec);
        return (!ec && sz > 0) ? p : "";
    }
    void request(const std::string& url, const std::string& kind = "poster") {
        bool web = url.compare(0, 7, "http://") == 0 || url.compare(0, 8, "https://") == 0 || url.compare(0, 7, "file://") == 0;  // (file: the demo's pictures)
        if (!url.empty() && web && local(url, kind).empty()) fetcher_.request({url, kind});
    }
    void close() { fetcher_.close(); }
    bool idle() { return fetcher_.idle(); }

private:
    using Key = std::pair<std::string, std::string>;
    std::string folder_;
    Log log_;
    Done done_;
    HttpTransport* http_;
    Fetch fetch_;
    std::mutex fail_mx_;
    int failed_ = 0, slow_ = 0;
    EpgFetcher<Key, std::string> fetcher_;

    std::string http_get(const std::string& url) {
        if (!http_) throw FetchError("RuntimeError", "no transport");
        HttpRequest rq;
        rq.url = url;
        rq.connect_timeout = 5;
        rq.read_timeout = 20;
        rq.max_bytes = static_cast<long long>(MAX_BYTES) + 1;
        HttpResponse r = http_->send(rq);
        if (r.status >= 400) throw FetchError("HTTPError", std::to_string(r.status) + " Error");
        if (r.body.empty() || r.body.size() > MAX_BYTES) throw FetchError("ValueError", "not a usable image");
        return std::move(r.body);
    }
    std::string get(const Key& key) {
        const std::string& url = key.first;
        const std::string& kind = key.second;
        auto t0 = std::chrono::steady_clock::now();
        try {
            std::string data;
            if (url.compare(0, 7, "file://") == 0) {  // a picture on this computer (the demo's)
                std::string f = url.substr(7);
                if (f.size() > 2 && f[0] == '/' && f[2] == ':') f.erase(0, 1);  // file:///C:/x on Windows
                auto got = fsu::read(f);
                if (!got || got->empty() || got->size() > MAX_BYTES) throw FetchError("ValueError", "not a usable image");
                data = std::move(*got);
            } else {
                data = fetch_(shrink_art(url, kind));
            }
            double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            if (log_ && took >= 1.0) {  // a slow one: how long, how big, and how many more were waiting (the first few only)
                bool say = false;
                {
                    std::lock_guard<std::mutex> g(fail_mx_);
                    say = ++slow_ <= 25;
                }
                if (say) {
                    char b[64];
                    std::snprintf(b, sizeof b, "%.1f s, %zu KB, %zu waiting", took, data.size() / 1024, fetcher_.queued());
                    log_(std::string("artwork slow (") + kind + "): " + b + ": " + utf8_prefix_chars(url, 90));
                }
            }
            std::error_code ec;
            std::filesystem::create_directories(folder_, ec);
            std::string p = path(url, kind);
            std::string tmp = p + "." + std::to_string(std::hash<std::thread::id>()(std::this_thread::get_id())) + ".tmp";
            if (!fsu::write(tmp, data)) {
                fsu::remove(tmp);
                throw FetchError("OSError", "cannot write " + tmp);
            }
            if (!fsu::replace(tmp, p)) {
                fsu::remove(tmp);
                throw FetchError("OSError", "cannot replace " + p);
            }
            return p;
        } catch (const std::exception& e) {
            bool say = false;
            {
                std::lock_guard<std::mutex> g(fail_mx_);
                failed_++;
                say = failed_ <= 5;
            }
            if (log_ && say) {  // the first few, so a problem shows in the log without it filling up
                std::string name = "Exception";
                if (auto* fe = dynamic_cast<const FetchError*>(&e))
                    name = fe->name;
                else if (auto* ne = dynamic_cast<const NetError*>(&e))
                    name = ne->kind;
                log_("artwork not fetched (" + kind + ") " + utf8_prefix_chars(url, 120) + ": " + name + ": " + e.what());
            }
            throw;
        }
    }
    void finished(const Key& key, const std::string& path) {
        if (!path.empty() && done_) done_(key.first, key.second, path);
    }
    // url[:n] in characters, as Python slices a str
    static std::string utf8_prefix_chars(const std::string& s, size_t n) {
        size_t i = 0, count = 0;
        while (i < s.size() && count < n) {
            unsigned char c = static_cast<unsigned char>(s[i]);
            i += c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
            count++;
        }
        return s.substr(0, std::min(i, s.size()));
    }
};

// Does this guide link answer with an XMLTV guide? Reads only the start of it (gzip is unpacked), so a big guide is not
// downloaded. Returns (ok, what was found).
inline std::pair<bool, std::string> check_guide_link(const std::string& url, HttpTransport& http) {
    HttpResponse r;
    try {
        HttpRequest rq;
        rq.url = url;
        rq.connect_timeout = 10;
        rq.read_timeout = 20;
        rq.max_bytes = 512 * 1024;
        r = http.send(rq);
    } catch (const NetError& e) {
        return {false, "no answer (" + e.kind + ")"};
    } catch (const std::exception&) {
        return {false, "no answer (Exception)"};
    }
    if (r.status >= 400) return {false, "HTTP " + std::to_string(r.status)};
    const size_t CHUNK = 64 * 1024;
    size_t pos = 0;
    auto next = [&]() -> std::optional<std::string> {  // the next chunk of the body, as iter_content(64 KB) gives it
        if (pos >= r.body.size()) return std::nullopt;
        std::string c = r.body.substr(pos, CHUNK);
        pos += c.size();
        return c;
    };
    std::string head;
    while (auto c = next()) {
        head += *c;
        if (head.size() >= 128 * 1024 || head.size() >= 2) break;
    }
    if (head.empty()) return {false, "empty"};
    bool gz = head.size() >= 2 && head[0] == '\x1f' && head[1] == '\x8b';
    std::string text = head;
    if (gz) {
        z_stream z{};
        if (inflateInit2(&z, 31) != Z_OK) return {false, "damaged gzip"};
        bool ended = false, bad = false;
        auto feed = [&](const std::string& in, std::string& out) {
            if (ended || bad) return;
            z.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(in.data()));
            z.avail_in = static_cast<uInt>(in.size());
            char buf[65536];
            while (z.avail_in > 0) {
                z.next_out = reinterpret_cast<Bytef*>(buf);
                z.avail_out = sizeof buf;
                int rc = inflate(&z, Z_NO_FLUSH);
                out.append(buf, sizeof buf - z.avail_out);
                if (rc == Z_STREAM_END) {
                    ended = true;
                    break;
                }
                if (rc != Z_OK && rc != Z_BUF_ERROR) {
                    bad = true;
                    break;
                }
                if (rc == Z_BUF_ERROR && z.avail_out != 0) break;
            }
        };
        text.clear();
        feed(head, text);
        while (!bad && text.size() < 64 * 1024) {
            auto c = next();
            if (!c) break;
            feed(*c, text);
        }
        inflateEnd(&z);
        if (bad) return {false, "damaged gzip"};
    }
    std::string low = text.substr(0, 200000);
    for (auto& ch : low)
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch + 32);
    auto has = [&](const std::string& s, size_t limit = std::string::npos) {
        return low.substr(0, limit).find(s) != std::string::npos;
    };
    if (has("<tv") || has("<channel") || has("<programme")) return {true, std::string("a guide") + (gz ? " (gzip)" : "")};
    if (has("<html", 2000)) return {false, "a web page, not a guide"};
    return {false, "not an XMLTV guide"};
}

}  // namespace arm
