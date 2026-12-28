// Runs the scenarios of make_boxnet_cases.py through the C++ box clients against a scripted box.
#include <fstream>
#include <sstream>
#include "../core/box_clients.h"
using namespace arm;

struct FakeBox : HttpTransport {
    const Json& c; std::vector<std::string>& log; std::map<std::string, int> n;
    FakeBox(const Json& cc, std::vector<std::string>& l) : c(cc), log(l) {}
    static std::string g(double v) { char b[32]; std::snprintf(b, sizeof b, "%g", v); return b; }
    HttpResponse get(const std::string&, const Params&, double, double) override { throw std::runtime_error("unused"); }
    HttpResponse send(const HttpRequest& rq) override {
        std::string q, f;
        for (const auto& kv : rq.params) { if (!q.empty()) q += "&"; q += kv.first + "=" + kv.second; }
        for (const auto& kv : rq.form) { if (!f.empty()) f += "&"; f += kv.first + "=" + kv.second; }
        std::string a = rq.auth.on() ? rq.auth.kind : "None";
        log.push_back(rq.method + " " + rq.url + "?" + q + " form=" + f + " auth=" + a + " t=" + g(rq.connect_timeout) + "," + g(rq.read_timeout));
        bool guide = rq.url.compare(0, 25, "https://api.hdhomerun.com") == 0;
        std::string rest = rq.url.substr(rq.url.find("://") + 3);
        std::string path = guide ? rq.url : (rest.find('/') != std::string::npos ? rest.substr(rest.find('/')) : "/");
        std::string first;
        bool has_first = false;
        if (!rq.params.empty()) { first = rq.params[0].second; has_first = true; }
        else if (!rq.form.empty()) { first = rq.form[0].second; has_first = true; }
        const Json routes = c.get("routes");
        std::string key = path;
        if (has_first && routes.has(path + "|" + first)) key = path + "|" + first;
        const Json lst = routes.get(key);
        HttpResponse r;
        if (!lst.is_array()) { r.status = 404; return r; }
        int i = n[key]++;
        const Json spec = lst.at(std::min<size_t>(static_cast<size_t>(i), lst.size() - 1));
        const Json need = c.get("need");
        if (need.is_string() && !guide) {
            bool ok = rq.auth.on() && rq.auth.kind == need.str() && rq.auth.user == "bob" && rq.auth.pass == c.get("pw").str();
            if (!ok) { r.status = 401; r.headers["www-authenticate"] = need.str() == "digest" ? "Digest realm=\"x\", nonce=\"n\"" : "Basic realm=\"x\""; return r; }
        }
        if (spec.has("fail")) throw NetError(spec.get("fail").str(), "boom");
        r.status = spec.has("status") ? static_cast<int>(spec.get("status").number()) : 200;
        r.body = spec.has("json") ? spec.get("json").dump(false, false) : (spec.has("body") ? spec.get("body").str() : "");
        return r;
    }
};
static std::string hex(const std::string& s) { static const char* d = "0123456789abcdef"; std::string o; for (unsigned char c : s) { o += d[c >> 4]; o += d[c & 15]; } return o; }
static std::string ename(const std::exception& e) {
    if (auto* ne = dynamic_cast<const NetError*>(&e)) return ne->kind;
    if (dynamic_cast<const XmlParseError*>(&e)) return "XmlParseError";
    if (dynamic_cast<const ParseError*>(&e)) return "ValueError";
    if (dynamic_cast<const LocalizedError*>(&e)) return std::string("LocalizedError:") + e.what();
    std::string w = e.what(); auto p = w.find(':');
    return p == std::string::npos ? w : w.substr(0, p);
}
static Json strs(const std::vector<std::string>& v) { Json a = Json::array(); for (auto& x : v) a.push(Json(x)); return a; }

int main(int, char** argv) {
    std::ifstream f(argv[1]);
    std::stringstream ss; ss << f.rdbuf();
    auto cases = Json::parse(ss.str());
    if (!cases) { std::fprintf(stderr, "bad cases\n"); return 2; }
    Json out = Json::array();
    for (const auto& c : cases->items()) {
        std::vector<std::string> log;
        FakeBox net(c, log);
        double mono = c.get("mono0").number();
        std::string kind = c.get("kind").str(), server = c.get("server").str(), user = c.get("user").str(), pw = c.get("pw").str();
        const Json opts = c.get("options");
        std::unique_ptr<BoxClient> cl;
        if (kind == "tvheadend") cl = std::make_unique<TvheadendClient>(net, server, user, pw, opts);
        else if (kind == "enigma2") cl = std::make_unique<Enigma2Client>(net, server, user, pw, opts);
        else cl = std::make_unique<HDHomeRunClient>(net, server, user, pw, opts);
        cl->mono = [&] { return mono; };
        auto rowid = [&](const Json& rows, const Json& k) -> Json {
            if (!k.is_number()) return Json(0);
            if (!rows.size()) return Json(0);
            long long n = static_cast<long long>(rows.size()), i = ((k.integer() % n) + n) % n;
            return rows.at(static_cast<size_t>(i)).get("stream_id");
        };
        Json res = Json::array();
        const Json ops = c.get("ops");
        for (const auto& op : ops.items()) {
            std::string m = op.at(0).str();
            Json a = op.size() > 1 ? op.at(1) : Json();
            Json r;
            try {
                if (m == "advance_mono") mono += a.number();
                else if (m == "live_url_n") r = Json(cl->live_url(a.is_number() ? rowid(cl->live_streams(Json()), a) : a, "ts"));
                else if (m == "live_url") r = Json(cl->live_url(a, "ts"));
                else if (m == "vod_url_n") r = Json(cl->vod_url(a.is_number() ? rowid(cl->vod_streams(Json()), a) : a, Json()));
                else if (m == "vod_url") r = Json(cl->vod_url(a, Json()));
                else if (m == "vod_info_n") r = cl->vod_info(a.is_number() ? rowid(cl->vod_streams(Json()), a) : a);
                else if (m == "vod_info") r = cl->vod_info(a);
                else if (m == "add_timer_n") {
                    Json id = rowid(cl->live_streams(Json()), a);
                    std::pair<bool, std::string> t;
                    if (auto* e = dynamic_cast<Enigma2Client*>(cl.get())) t = e->add_timer(id, 1700000000.7, 1700003600.2, "T", "d");
                    else t = dynamic_cast<TvheadendClient*>(cl.get())->add_timer(id, 1700000000.7, 1700003600.2, "T", "d");
                    Json p = Json::array(); p.push(Json(t.first)); p.push(Json(t.second)); r = p;
                }
                else if (m == "zap_n") r = Json(dynamic_cast<Enigma2Client*>(cl.get())->zap(rowid(cl->live_streams(Json()), a)));
                else if (m == "power") r = Json(dynamic_cast<Enigma2Client*>(cl.get())->power(static_cast<int>(a.number())));
                else if (m == "link_ready") r = Json(cl->link_ready());
                else if (m == "xmltv") r = Json(hex(cl->xmltv()));
                else if (m == "clear_list_cache") cl->clear_list_cache();
                else if (m == "authenticate") r = cl->authenticate();
                else if (m == "account_info") r = cl->account_info();
                else if (m == "live_categories") r = cl->live_categories();
                else if (m == "vod_categories") r = cl->vod_categories();
                else if (m == "live_streams") r = cl->live_streams(a);
                else if (m == "vod_streams") r = cl->vod_streams(a);
                else throw std::runtime_error("unknown op " + m);
                Json ok = Json::object(); ok.set("ok", r); res.push(ok);
            } catch (const std::exception& e) { Json o = Json::object(); o.set("err", ename(e)); res.push(o); }
        }
        Json o = Json::object();
        o.set("res", res); o.set("calls", strs(log));
        out.push(o);
    }
    std::puts(out.dump(true).c_str());
    return 0;
}
