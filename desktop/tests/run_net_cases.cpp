// Runs the scenarios of make_net_cases.py through the C++ Xtream and M3U clients, against a scripted fake server.
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include "../core/clients.h"
using namespace arm;

struct FakeNet : HttpTransport {
    Json routes; std::vector<std::string>& log; std::map<std::string, int> n; bool m3u; std::string m3u_body; std::string m3u_enc;
    FakeNet(Json r, std::vector<std::string>& l, bool m) : routes(std::move(r)), log(l), m3u(m) {}
    HttpResponse get(const std::string& url, const Params& params, double ct, double rt) override {
        std::string q;
        for (const auto& kv : params) { if (!q.empty()) q += "&"; q += kv.first + "=" + kv.second; }
        log.push_back("GET " + url + "?" + q + " t=(" + std::to_string(static_cast<int>(ct)) + ", " + std::to_string(static_cast<int>(rt)) + ")");
        std::string key = "m3u"; Json lst = routes;
        if (!m3u) {
            key = "authenticate";
            if (url.size() >= 9 && url.compare(url.size() - 9, 9, "xmltv.php") == 0) key = "xmltv";
            else for (const auto& kv : params) if (kv.first == "action" && !kv.second.empty()) key = kv.second;
            lst = routes.get(key);
        }
        int i = n[key]++;
        Json spec = lst.at(std::min<size_t>(static_cast<size_t>(i), lst.size() - 1));
        if (spec.has("fail")) throw NetError(spec.get("fail").str(), "boom");
        HttpResponse r; r.status = static_cast<int>(spec.get("status").number());
        std::string enc = spec.has("enc") ? spec.get("enc").str() : "";
        r.encoding = m3u ? m3u_enc : enc;
        if (m3u) r.body = spec.get("empty").truthy() ? "" : m3u_body;
        else if (spec.get("kind") == Json("json")) r.body = spec.get("value").dump(false, false);
        else r.body = spec.get("body").str();
        return r;
    }
};

static std::string hex(const std::string& s) { static const char* d = "0123456789abcdef"; std::string o; for (unsigned char c : s) { o += d[c >> 4]; o += d[c & 15]; } return o; }
static std::string ename(const std::exception& e) {
    if (auto* ne = dynamic_cast<const NetError*>(&e)) return ne->kind;
    if (dynamic_cast<const ParseError*>(&e)) return "ValueError";
    if (dynamic_cast<const LocalizedError*>(&e)) return std::string("LocalizedError:") + e.what();
    std::string w = e.what();
    if (w.compare(0, 17, "FileNotFoundError") == 0) return "FileNotFoundError";
    return w;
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
static NaiveTime naive(const Json& f) { NaiveTime t; t.Y = static_cast<int>(f.at(0).number()); t.m = static_cast<int>(f.at(1).number()); t.d = static_cast<int>(f.at(2).number()); t.H = static_cast<int>(f.at(3).number()); t.M = static_cast<int>(f.at(4).number()); t.S = static_cast<int>(f.at(5).number()); return t; }
static Json strs(const std::vector<std::string>& v) { Json a = Json::array(); for (auto& x : v) a.push(Json(x)); return a; }
static std::string cp1252_bytes(const std::string& utf8) {       // the characters these scenarios use
    std::string o;
    for (char32_t c : to_cps(utf8)) o += static_cast<char>(c < 0x100 ? c : '?');
    return o;
}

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
        double wall = c.get("wall0").number(), mono = c.get("mono0").number();
        std::string dir = "/tmp/cc_cpp_net/" + std::to_string(idx);
        std::filesystem::remove_all(dir); std::filesystem::create_directories(dir);
        Json res = Json::array();
        std::unique_ptr<FakeNet> net;
        std::unique_ptr<XtreamClient> xt; std::unique_ptr<M3UClient> mc; Client* cl = nullptr;
        const Json ops = c.get("ops");
        if (c.get("kind") == Json("xtream")) {
            std::optional<std::string> cache;
            if (c.get("use_cache").truthy()) {
                cache = dir + "/lists_p.json";
                const Json seeds = c.get("seed");
                for (const auto& sd : seeds.items()) {
                    std::string fn = fname(*cache, sd.get("key"));
                    fsu::make_dirs(fsu::parent(fn)); fsu::write(fn, sd.get("data").dump()); fsu::set_mtime(fn, sd.get("mtime").number());
                }
                const Json single = c.get("single");
                if (single.is_object()) { fsu::write(*cache, single.get("text").str()); fsu::set_mtime(*cache, single.get("mtime").number()); }
            }
            net = std::make_unique<FakeNet>(c.get("routes"), log, false);
            xt = std::make_unique<XtreamClient>(c.get("server").str(), c.get("user").str(), c.get("pass").str(), *net, cache);
            xt->wall = [&] { return wall; }; xt->mono = [&] { return mono; };
            cl = xt.get();
        } else {
            std::string mode = c.get("mode").str();
            std::string mp = "/tmp/cc_m3u/" + std::to_string(idx) + ".m3u";
            std::filesystem::create_directories("/tmp/cc_m3u");
            if (mode == "file") fsu::write(mp, c.get("text").str());
            else if (mode == "file_cp1252") fsu::write(mp, cp1252_bytes(c.get("latin_text").str()));
            else std::filesystem::remove(mp);
            std::string url = mode == "http" || mode == "http_latin" ? "http://m3u.example/list.m3u" : mode == "badfile" ? "file:///tmp/cc_m3u/missing" + std::to_string(idx) + ".m3u" : "file://" + mp;
            net = std::make_unique<FakeNet>(c.get("routes"), log, true);
            net->m3u_enc = mode == "http_latin" ? "iso-8859-1" : "";
            net->m3u_body = mode == "http_latin" ? cp1252_bytes(c.get("latin_text").str()) : c.get("text").str();
            mc = std::make_unique<M3UClient>(url, *net);
            mc->wall = [&] { return wall; }; mc->mono = [&] { return mono; };
            cl = mc.get();
        }
        for (const auto& op : ops.items()) {
            std::string m = op.at(0).str();
            std::vector<Json> a;
            for (size_t i = 1; i < op.size(); i++) a.push_back(op.at(i));
            Json r;
            try {
                if (m == "advance_wall") wall += a[0].number();
                else if (m == "advance_mono") mono += a[0].number();
                else if (m == "refetch_after") r = Json(xt->ListCache::refetch_after());
                else if (m == "epg_url") r = Json(mc->epg_url());
                else if (m == "change_server") { if (a[0].str() == "empty") mc->server = ""; }
                else if (m == "timeshift_urls") r = strs(cl->timeshift_urls(a[0], naive(a[1]), static_cast<long long>(a[2].number())));
                else if (m == "vod_url") r = Json(cl->vod_url(a[0], a[1].str().empty() ? Json() : a[1]));
                else if (m == "episode_url") r = Json(cl->episode_url(a[0], a[1].str().empty() ? Json() : a[1]));
                else if (m == "live_url") r = Json(cl->live_url(a[0], a.size() > 1 ? a[1].str() : "ts"));
                else if (m == "clear_list_cache") cl->clear_list_cache();
                else if (m == "authenticate") r = cl->authenticate();
                else if (m == "account_info") r = cl->account_info();
                else if (m == "live_categories") r = cl->live_categories();
                else if (m == "vod_categories") r = cl->vod_categories();
                else if (m == "series_categories") r = cl->series_categories();
                else if (m == "live_streams") r = cl->live_streams(a[0]);
                else if (m == "vod_streams") r = cl->vod_streams(a[0]);
                else if (m == "series_list") r = cl->series_list(a[0]);
                else if (m == "series_info") r = cl->series_info(a[0]);
                else if (m == "vod_info") r = cl->vod_info(a[0]);
                else if (m == "epg_table") r = cl->epg_table(a[0]);
                else if (m == "short_epg") r = cl->short_epg(a[0], static_cast<int>(a[1].number()));
                else if (m == "xmltv") r = Json(hex(cl->xmltv()));
                else throw std::runtime_error("unknown op " + m);
                Json ok = Json::object(); ok.set("ok", r); res.push(ok);
            } catch (const std::exception& e) { Json o = Json::object(); o.set("err", ename(e)); res.push(o); }
        }
        Json o = Json::object();
        o.set("res", res); o.set("calls", strs(log)); o.set("files", files_of(dir));
        o.set("max", xt && xt->max_connections ? Json(static_cast<int64_t>(*xt->max_connections)) : Json());
        out.push(o);
    }
    std::puts(out.dump(true).c_str());
    return 0;
}
