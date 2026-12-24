// Runs the scenarios of make_fetch_cases.py through the C++ fetcher queue, artwork cache and guide link check.
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>
#include "../core/guide_fetch.h"
using namespace arm;
namespace fs = std::filesystem;

static std::string b64(const std::string& s) {
    static int T[256]; static bool init = false;
    if (!init) { for (int i = 0; i < 256; i++) T[i] = -1; const char* a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; for (int i = 0; i < 64; i++) T[static_cast<unsigned char>(a[i])] = i; init = true; }
    std::string o; int v = 0, bits = -8;
    for (unsigned char c : s) { if (T[c] < 0) continue; v = ((v & 0xFFFF) << 6) + T[c]; bits += 6; if (bits >= 0) { o += static_cast<char>((v >> bits) & 0xFF); bits -= 8; } }
    return o;
}
static bool wait(const std::function<bool()>& cond, double secs = 5.0) {
    auto t0 = std::chrono::steady_clock::now();
    while (!cond()) {
        if (std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() > secs) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return true;
}
struct Sem {
    std::mutex m; std::condition_variable cv; int n = 0;
    void release() { { std::lock_guard<std::mutex> g(m); n++; } cv.notify_one(); }
    void acquire() { std::unique_lock<std::mutex> l(m); cv.wait(l, [&] { return n > 0; }); n--; }
};
struct Fake : HttpTransport {
    int status; std::string fail, body;
    HttpResponse get(const std::string&, const Params&, double, double) override { throw std::runtime_error("unused"); }
    HttpResponse send(const HttpRequest&) override {
        if (!fail.empty()) throw NetError(fail, "x");
        HttpResponse r; r.status = status; r.body = body; return r;
    }
};
static Json strs(const std::vector<std::string>& v) { Json a = Json::array(); for (auto& x : v) a.push(Json(x)); return a; }

int main(int, char** argv) {
    std::ifstream f(argv[1]);
    std::stringstream ss; ss << f.rdbuf();
    auto cases = Json::parse(ss.str());
    if (!cases) { std::fprintf(stderr, "bad cases\n"); return 2; }
    Json all = Json::array();
    size_t n = 0;
    for (const auto& c : cases->items()) {
        std::string t = c.get("t").str();
        Json o = Json::object();
        if (t == "queue") {
            std::mutex mx; std::vector<int> started; std::vector<std::pair<int, std::string>> done;
            Sem sem; std::set<int> fail;
            const Json fj = c.get("fail");
            for (const auto& k : fj.items()) fail.insert(static_cast<int>(k.number()));
            auto sz = [&](auto& v) { std::lock_guard<std::mutex> g(mx); return v.size(); };
            EpgFetcher<int, std::string> q([&](const int& sid) -> std::string {
                { std::lock_guard<std::mutex> g(mx); started.push_back(sid); }
                sem.acquire();
                if (fail.count(sid)) throw std::runtime_error("boom");
                return "v";
            }, [&](const int& sid, const std::string& v) { std::lock_guard<std::mutex> g(mx); done.push_back({sid, v}); }, 1);
            auto step = [&] {
                size_t k = sz(done);
                sem.release();
                wait([&] { return sz(done) == k + 1; });
                wait([&] { return q.queued() == 0 || sz(started) == sz(done) + 1; });
            };
            q.request(-1); wait([&] { return sz(started) == 1; });
            const Json ops = c.get("ops");
            for (const auto& op : ops.items()) {
                if (op.at(0).str() == "req") {
                    bool idle = sz(started) == sz(done);
                    q.request(static_cast<int>(op.at(1).number()));
                    if (idle) wait([&] { return sz(started) == sz(done) + 1; });
                }
                else if (sz(started) > sz(done)) step();
            }
            while (sz(started) > sz(done)) step();
            q.close();
            Json st = Json::array(), dn = Json::array();
            for (int s : started) st.push(Json(static_cast<int64_t>(s)));
            for (auto& d : done) { Json p = Json::array(); p.push(Json(static_cast<int64_t>(d.first))); Json info = Json::object(); if (!d.second.empty()) info.set("v", Json(static_cast<int64_t>(d.first))); p.push(info); dn.push(p); }
            o.set("started", st); o.set("done", dn);
        } else if (t == "art") {
            std::string d = "/tmp/cc_art_cpp/s" + std::to_string(n);
            std::error_code ec; fs::remove_all(d, ec);
            std::vector<std::string> fetched, logs, local; std::mutex mx; Json done = Json::array();
            ArtCache cache(d, [&](const std::string& u, const std::string& k, const std::string& p) {
                std::lock_guard<std::mutex> g(mx);
                Json r = Json::array(); r.push(Json(u)); r.push(Json(k)); r.push(Json(fs::path(p).filename().string())); done.push(r);
            }, 1, [&](const std::string& url) -> std::string {
                { std::lock_guard<std::mutex> g(mx); fetched.push_back(url); }
                auto ends = [&](const char* s) { std::string e = s; return url.size() >= e.size() && url.compare(url.size() - e.size(), e.size(), e) == 0; };
                if (ends("bad.jpg")) throw FetchError("RuntimeError", "boom");
                if (ends("val.jpg")) throw FetchError("ValueError", "not a usable image");
                if (ends("empty.jpg")) return "";
                return "IMG" + (url.size() > 20 ? url.substr(url.size() - 20) : url);
            }, [&](const std::string& m) { std::lock_guard<std::mutex> g(mx); logs.push_back(m); });
            const Json ops = c.get("ops");
            for (const auto& op : ops.items()) {
                if (op.at(0).str() == "req") { cache.request(op.at(1).str(), op.at(2).str()); wait([&] { return cache.idle(); }); std::this_thread::sleep_for(std::chrono::milliseconds(30)); }
                else local.push_back(fs::path(cache.local(op.at(1).str(), op.at(2).str())).filename().string());
            }
            cache.close();
            std::vector<std::pair<std::string, int64_t>> files;
            if (fs::is_directory(d)) for (const auto& e : fs::directory_iterator(d)) files.push_back({e.path().filename().string(), static_cast<int64_t>(fs::file_size(e.path()))});
            std::sort(files.begin(), files.end());
            Json fl = Json::array();
            for (auto& x : files) { Json p = Json::array(); p.push(Json(x.first)); p.push(Json(x.second)); fl.push(p); }
            o.set("fetched", strs(fetched)); o.set("done", done); o.set("log", strs(logs)); o.set("local", strs(local)); o.set("files", fl);
        } else {
            Fake fk; fk.status = static_cast<int>(c.get("status").number());
            fk.fail = c.get("fail").is_string() ? c.get("fail").str() : ""; fk.body = b64(c.get("body").str());
            auto r = check_guide_link("http://x.example/g.xml", fk);
            Json a = Json::array(); a.push(Json(r.first)); a.push(Json(r.second));
            all.push(a); n++;
            continue;
        }
        all.push(o); n++;
    }
    std::puts(all.dump(true).c_str());
    return 0;
}
