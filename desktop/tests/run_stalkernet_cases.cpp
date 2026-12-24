// Runs the scenarios of make_stalkernet_cases.py through the C++ Stalker client, against a scripted portal.
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include "../core/stalker_client.h"
using namespace arm;

struct FakePortal : HttpTransport {
    const Json& routes; std::vector<std::string>& log; std::map<size_t, int>& n; std::map<std::string, std::string> session;
    FakePortal(const Json& r, std::vector<std::string>& l, std::map<size_t, int>& nn) : routes(r), log(l), n(nn) {}
    static std::string g(double v) { char b[32]; std::snprintf(b, sizeof b, "%g", v); return b; }
    void apply_session(const std::string& ua, const Params& headers, const std::string&) override {
        if (!ua.empty()) session["User-Agent"] = ua;
        for (const auto& h : headers) session[h.first] = h.second;
    }
    HttpResponse get(const std::string&, const Params&, double, double) override { throw std::runtime_error("unused"); }
    HttpResponse send(const HttpRequest& rq) override {
        std::string q, h;
        for (const auto& kv : rq.params) { if (!q.empty()) q += "&"; q += kv.first + "=" + kv.second; }
        for (const auto& kv : rq.headers) { if (!h.empty()) h += "|"; h += kv.first + ":" + kv.second; }
        log.push_back("GET " + rq.url + "?" + q + " t=" + g(rq.connect_timeout) + "," + g(rq.read_timeout) + " h=" + h);
        auto param = [&](const std::string& k) -> const std::string* { for (const auto& kv : rq.params) if (kv.first == k) return &kv.second; return nullptr; };
        long best = -1; int bs = -1;
        for (size_t i = 0; i < routes.size(); i++) {
            const Json r = routes.at(i);
            const std::string* t = param("type"); const std::string* a = param("action");
            if (!t || *t != r.get("t").str() || !a || *a != r.get("a").str()) continue;
            const Json ep = r.get("ep");
            if (ep.is_string() && (rq.url.size() < ep.str().size() || rq.url.compare(rq.url.size() - ep.str().size(), ep.str().size(), ep.str()) != 0)) continue;
            const Json qq = r.get("q");
            bool ok = true;
            for (const auto& kv : qq.members()) { const std::string* v = param(kv.first); if (!v || *v != kv.second.str()) { ok = false; break; } }
            if (!ok) continue;
            int sc = static_cast<int>(qq.size()) * 2 + (ep.is_string() ? 1 : 0);
            if (sc > bs) { best = static_cast<long>(i); bs = sc; }
        }
        HttpResponse r;
        if (best < 0) { r.status = 404; return r; }
        int k = n[static_cast<size_t>(best)]++;
        const Json seq = routes.at(static_cast<size_t>(best)).get("seq");
        const Json spec = seq.at(std::min<size_t>(static_cast<size_t>(k), seq.size() - 1));
        if (spec.has("fail")) throw NetError(spec.get("fail").str(), "boom");
        r.status = spec.has("status") ? static_cast<int>(spec.get("status").number()) : 200;
        r.body = spec.has("json") ? spec.get("json").dump(false, false) : (spec.has("body") ? spec.get("body").str() : "");
        if (spec.has("enc")) r.encoding = spec.get("enc").str();
        return r;
    }
};
static std::string hex(const std::string& s) { static const char* d = "0123456789abcdef"; std::string o; for (unsigned char c : s) { o += d[c >> 4]; o += d[c & 15]; } return o; }
static std::string ename(const std::exception& e) {
    if (auto* ne = dynamic_cast<const NetError*>(&e)) return ne->kind;
    if (dynamic_cast<const ParseError*>(&e)) return "ValueError";
    if (dynamic_cast<const LocalizedError*>(&e)) return std::string("LocalizedError:") + e.what();
    std::string w = e.what(); auto p = w.find(':');
    return p == std::string::npos ? w : w.substr(0, p);
}
static Json files_of(const std::string& dir) {
    Json o = Json::object();
    std::error_code ec;
    for (auto it = std::filesystem::recursive_directory_iterator(dir, ec); !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
        if (!it->is_regular_file()) continue;
        std::string p = it->path().string();
        Json v = Json::array(); v.push(Json(hex(*fsu::read(p)))); v.push(Json(*fsu::mtime(p)));
        o.set(std::filesystem::relative(it->path(), dir).string(), v);
    }
    return o;
}
static std::string fname(const std::string& base, const Json& key) {
    std::string name;
    for (size_t i = 0; i < key.size(); i++) { if (i) name += '\x1f'; if (!key.at(i).is_null()) name += py_str(key.at(i)); }
    return base.substr(0, base.size() - 5) + ".d/" + sha1_hex(name).substr(0, 24) + ".json";
}
static Json strs(const std::vector<std::string>& v) { Json a = Json::array(); for (auto& x : v) a.push(Json(x)); return a; }

int main(int, char** argv) {
    std::ifstream f(argv[1]);
    std::stringstream ss; ss << f.rdbuf();
    auto cases = Json::parse(ss.str());
    if (!cases) { std::fprintf(stderr, "bad cases\n"); return 2; }
    Json out = Json::array();
    int idx = -1;
    for (const auto& c : cases->items()) {
        idx++;
        std::vector<std::string> log;
        std::map<size_t, int> counts;
        double wall = c.get("wall0").number(), mono = c.get("mono0").number();
        std::string dir = "/tmp/cc_cpp_stnet/" + std::to_string(idx);
        std::filesystem::remove_all(dir); std::filesystem::create_directories(dir);
        std::optional<std::string> cache;
        if (c.get("use_cache").truthy()) {
            cache = dir + "/lists_p.json";
            const Json seeds = c.get("seed");
            for (const auto& sd : seeds.items()) {
                std::string fn = fname(*cache, sd.get("key"));
                std::filesystem::create_directories(std::filesystem::path(fn).parent_path());
                fsu::write(fn, sd.get("data").dump()); fsu::set_mtime(fn, sd.get("mtime").number());
            }
        }
        const Json routes = c.get("routes");
        std::unique_ptr<FakePortal> net;
        std::unique_ptr<StalkerClient> cl;
        Json headers = Json::array();
        auto fresh = [&] {
            net = std::make_unique<FakePortal>(routes, log, counts);
            cl = std::make_unique<StalkerClient>(c.get("server").str(), c.get("mac").str(), *net, cache);
            cl->wall = [&] { return wall; }; cl->mono = [&] { return mono; };
            Json h = Json::object();
            for (const auto& kv : net->session) h.set(kv.first, kv.second);
            headers.push(h);
        };
        fresh();
        auto rid = [&](const Json& rows, const Json& k, const char* field) -> Json {
            if (!rows.size()) return Json(0);
            long long n = static_cast<long long>(rows.size()), i = ((k.integer() % n) + n) % n;
            return rows.at(static_cast<size_t>(i)).get(field);
        };
        auto live_id = [&](const Json& k) { return rid(cl->live_streams(Json()), k, "stream_id"); };
        auto span = [&](const Json& op, double& start, std::optional<double>& stop) {
            start = c.get("wall0").number() + op.at(2).number();
            std::string m = op.at(3).str();
            if (m == "none") stop.reset(); else if (m == "plus") stop = start + 3600; else stop = start - 10;
        };
        Json res = Json::array();
        const Json ops = c.get("ops");
        for (const auto& op : ops.items()) {
            std::string m = op.at(0).str();
            Json a = op.size() > 1 ? op.at(1) : Json();
            Json r;
            try {
                if (m == "advance") { mono += op.at(1).number(); wall += op.at(2).number(); }
                else if (m == "reopen") fresh();
                else if (m == "get_refetch") r = Json(cl->ListCache::refetch_after());
                else if (m == "live_url_n") r = Json(cl->live_url(live_id(a), ""));
                else if (m == "vod_url_n") r = Json(cl->vod_url(rid(cl->vod_streams(Json()), a, "stream_id"), Json()));
                else if (m == "vod_info_n") r = cl->vod_info(rid(cl->vod_streams(Json()), a, "stream_id"));
                else if (m == "series_info_n") r = cl->series_info(rid(cl->series_list(Json()), a, "series_id"));
                else if (m == "episode_url_n") {
                    Json si = cl->series_info(rid(cl->series_list(Json()), a, "series_id"));
                    std::vector<Json> eps;
                    const Json all = si.get("episodes");
                    for (const auto& kv : all.members()) { const Json v = kv.second; for (const auto& e : v.items()) eps.push_back(e); }
                    long long n = static_cast<long long>(eps.size());
                    r = Json(cl->episode_url(n ? eps[static_cast<size_t>(((op.at(2).integer() % n) + n) % n)].get("id") : Json(0), Json()));
                }
                else if (m == "forget_link_n") cl->forget_link(live_id(a));
                else if (m == "link_ready_n") r = Json(cl->link_ready(a.str(), live_id(op.at(2))));
                else if (m == "short_epg_n") r = cl->short_epg(live_id(a), static_cast<int>(op.at(2).integer()));
                else if (m == "epg_table_n") r = cl->epg_table(live_id(a));
                else if (m == "archive_table_n") r = cl->archive_table(live_id(a), op.at(2).integer());
                else if (m == "archive_link_n") { double st; std::optional<double> sp; span(op, st, sp); r = cl->archive_link(live_id(a), st, sp); }
                else if (m == "archive_programme_n") { double st; std::optional<double> sp; span(op, st, sp); r = cl->archive_programme(live_id(a), st, sp); }
                else if (m == "timeshift_n") { live_id(a); NaiveTime t; t.Y = 2023; r = strs(cl->timeshift_urls(Json(0), t, 60)); }
                else if (m == "clear_list_cache") cl->clear_list_cache();
                else if (m == "authenticate") r = cl->authenticate();
                else if (m == "account_info") r = cl->account_info();
                else if (m == "live_categories") r = cl->live_categories();
                else if (m == "vod_categories") r = cl->vod_categories();
                else if (m == "series_categories") r = cl->series_categories();
                else if (m == "live_streams") r = cl->live_streams(a);
                else if (m == "vod_streams") r = cl->vod_streams(a);
                else if (m == "series_list") r = cl->series_list(a);
                else if (m == "live_url") r = Json(cl->live_url(a, ""));
                else if (m == "vod_url") r = Json(cl->vod_url(a, Json()));
                else if (m == "episode_url") r = Json(cl->episode_url(a, Json()));
                else if (m == "xmltv") r = Json(hex(cl->xmltv()));
                else throw std::runtime_error("unknown op " + m);
                Json ok = Json::object(); ok.set("ok", r); res.push(ok);
            } catch (const std::exception& e) { Json o = Json::object(); o.set("err", ename(e)); res.push(o); }
        }
        Json o = Json::object();
        o.set("res", res); o.set("calls", strs(log)); o.set("files", files_of(dir));
        o.set("max", cl->max_connections ? Json(static_cast<int64_t>(*cl->max_connections)) : Json());
        o.set("headers", headers);
        out.push(o);
    }
    std::puts(out.dump(true).c_str());
    return 0;
}
