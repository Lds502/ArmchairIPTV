// Runs the scenarios of make_mk_cases.py through the C++ make_client (client choice, Nerd session settings, address hooks).
#include <filesystem>
#include <fstream>
#include <sstream>
#include "../core/make_client.h"
using namespace arm;

struct FakeNet : HttpTransport {
    const Json& c; std::vector<std::string>& log; std::map<std::string, std::string> headers, proxies;
    FakeNet(const Json& cc, std::vector<std::string>& l, bool ua) : c(cc), log(l) { if (ua) headers["User-Agent"] = "dopeIPTV/1.0"; }
    void apply_session(const std::string& ua, const Params& hs, const std::string& proxy) override {
        if (!ua.empty()) headers["User-Agent"] = ua;
        for (const auto& kv : hs) headers[kv.first] = kv.second;
        if (!proxy.empty()) { proxies["http"] = proxy; proxies["https"] = proxy; }
    }
    HttpResponse get(const std::string& url, const Params& params, double, double) override {
        std::string q;
        for (const auto& kv : params) { if (!q.empty()) q += "&"; q += kv.first + "=" + kv.second; }
        log.push_back("GET " + url + "?" + q);
        HttpResponse r; r.status = 200;
        if (c.get("kind") == Json("m3u")) { r.body = c.get("m3u").str(); return r; }
        std::string key = "authenticate";
        if (url.size() >= 9 && url.compare(url.size() - 9, 9, "xmltv.php") == 0) key = "xmltv";
        else for (const auto& kv : params) if (kv.first == "action" && !kv.second.empty()) key = kv.second;
        const Json routes = c.get("routes"); const Json lst = routes.get(key);
        r.body = lst.at(0).get("value").dump(false, false);
        return r;
    }
};
static Json mapj(const std::map<std::string, std::string>& m) { Json o = Json::object(); for (auto& kv : m) o.set(kv.first, kv.second); return o; }
static std::string ename(const std::exception& e) {
    if (dynamic_cast<const ParseError*>(&e)) return "ValueError";
    if (dynamic_cast<const LocalizedError*>(&e)) return "LocalizedError";
    std::string w = e.what(); auto p = w.find(':');
    return p == std::string::npos ? w : w.substr(0, p);
}
static Json strs(const std::vector<std::string>& v) { Json a = Json::array(); for (auto& x : v) a.push(Json(x)); return a; }
static NaiveTime naive(const Json& f) { NaiveTime t; t.Y = static_cast<int>(f.at(0).number()); t.m = static_cast<int>(f.at(1).number()); t.d = static_cast<int>(f.at(2).number()); t.H = static_cast<int>(f.at(3).number()); t.M = static_cast<int>(f.at(4).number()); t.S = static_cast<int>(f.at(5).number()); return t; }

int main(int, char** argv) {
    std::ifstream f(argv[1]);
    std::stringstream ss; ss << f.rdbuf();
    auto cases = Json::parse(ss.str());
    if (!cases) { std::fprintf(stderr, "bad cases\n"); return 2; }
    Json out = Json::array();
    for (const auto& c : cases->items()) {
        std::filesystem::remove_all("/tmp/cc_epg_cpp");
        MemorySettings st;
        const Json sj = c.get("settings");
        for (const auto& kv : sj.members()) st.set(kv.first, kv.second.str());
        std::vector<std::string> log;
        Json res = Json::array(), o = Json::object();
        const bool demo = c.get("kind") == Json("demo");
        const bool m3u = c.get("kind") == Json("m3u");
        FakeNet* net = nullptr;
        std::unique_ptr<Made> made; std::unique_ptr<DemoClient> dc; Client* cl = nullptr;
        try {
            if (demo) { dc = std::make_unique<DemoClient>(); cl = dc.get(); }
            else {
                ClientDeps d;
                d.settings = &st; d.cache_dir = "/tmp/cc_epg_cpp";
                d.new_http = [&] { auto p = std::make_unique<FakeNet>(c, log, !m3u); net = p.get(); return std::unique_ptr<HttpTransport>(std::move(p)); };
                made = make_client(c.get("playlist"), d);
                cl = made->client.get();
            }
        } catch (const std::exception& e) {
            Json er = Json::object(); er.set("err", ename(e)); res.push(er);
            o.set("res", res); o.set("session", Json()); o.set("calls", Json::array()); out.push(o); continue;
        }
        Json sess;
        if (net) { sess = Json::object(); sess.set("headers", mapj(net->headers)); sess.set("proxies", mapj(net->proxies)); }
        const Json ops = c.get("ops");
        for (const auto& op : ops.items()) {
            std::string m = op.at(0).str();
            Json r;
            try {
                if (m == "timeshift_urls") r = strs(cl->timeshift_urls(op.at(1), naive(op.at(2)), static_cast<long long>(op.at(3).number())));
                else if (m == "vod_url") r = Json(cl->vod_url(op.at(1), op.at(2)));
                else if (m == "episode_url") r = Json(cl->episode_url(op.at(1), op.at(2)));
                else if (m == "live_url") r = Json(cl->live_url(op.at(1), op.at(2).str()));
                else if (m == "live_streams") r = cl->live_streams(op.at(1));
                else if (m == "live_categories") r = cl->live_categories();
                else if (m == "authenticate") r = cl->authenticate();
                else throw std::runtime_error("unknown op");
                Json ok = Json::object(); ok.set("ok", r); res.push(ok);
            } catch (const std::exception& e) { Json er = Json::object(); er.set("err", ename(e)); res.push(er); }
        }
        o.set("res", res); o.set("session", sess); o.set("calls", strs(log));
        out.push(o);
    }
    std::puts(out.dump(true).c_str());
    return 0;
}
