// Runs the scenarios of make_plc_cases.py through the C++ CachedClient (the saved copy of a source's lists).
#include <filesystem>
#include <fstream>
#include <sstream>
#include "../core/playlist_cache.h"
using namespace arm;

struct Inner : OfflineClient {
    Json c; std::vector<std::string>& log; std::map<std::string, int> n;
    Inner(Json cc, std::vector<std::string>& l) : c(std::move(cc)), log(l) {}
    Json go(const std::string& method, const Json& arg, const std::string& key) {
        log.push_back(method + "(" + arg.dump(false, true) + ")");
        const Json routes = c.get("routes");
        const Json lst = routes.get(key);
        int i = n[key]++;
        Json spec = lst.is_array() && lst.size() ? lst.at(std::min<size_t>(static_cast<size_t>(i), lst.size() - 1)) : Json::object();
        if (!lst.is_array() || !lst.size()) spec.set("table", Json(true));
        if (spec.has("fail")) {
            std::string k = spec.get("fail").str();
            if (k == "ValueError") throw ParseError("boom");
            throw NetError(k, "boom");
        }
        if (spec.has("value")) return spec.get("value");
        const Json table = c.get("table");
        const Json t = table.get(method);
        if (t.is_null()) return Json();
        Json out = Json::array();
        bool all = method.size() > 10 && method.compare(method.size() - 10, 10, "categories") == 0;
        all = all || arg.is_null() || py_eq(arg, Json(""));
        for (size_t i2 = 0; i2 < t.size(); i2++) {
            const Json r = t.at(i2);
            if (all || py_str(r.get("category_id")) == py_str(arg)) out.push(r);
        }
        return out;
    }
    Json live_categories() override { return go("live_categories", Json(), "live_categories|null"); }
    Json vod_categories() override { return go("vod_categories", Json(), "vod_categories|null"); }
    Json series_categories() override { return go("series_categories", Json(), "series_categories|null"); }
    Json live_streams(const Json& x) override { return go("live_streams", x, "live_streams|" + x.dump()); }
    Json vod_streams(const Json& x) override { return go("vod_streams", x, "vod_streams|" + x.dump()); }
    Json series_list(const Json& x) override { return go("series_list", x, "series_list|" + x.dump()); }
    Json vod_info(const Json& i) override { log.push_back("vod_info"); Json o = Json::object(); o.set("i", i); return o; }
    Json series_info(const Json& i) override { log.push_back("series_info"); Json o = Json::object(); o.set("i", i); return o; }
    Json short_epg(const Json& i, int n2) override { log.push_back("short_epg"); Json a = Json::array(); a.push(i); a.push(Json(static_cast<int64_t>(n2))); return a; }
    Json epg_table(const Json& i) override { log.push_back("epg_table"); Json a = Json::array(); a.push(i); return a; }
    std::string live_url(const Json& i, const std::string& f) override { log.push_back("live_url"); return "u/" + py_str(i) + "/" + f; }
};

static std::string hex(const std::string& s) { static const char* d = "0123456789abcdef"; std::string o; for (unsigned char c : s) { o += d[c >> 4]; o += d[c & 15]; } return o; }
static std::string unhex(const std::string& h) { std::string o; for (size_t i = 0; i + 1 < h.size(); i += 2) o += static_cast<char>(std::stoi(h.substr(i, 2), nullptr, 16)); return o; }
static std::string ename(const std::exception& e) {
    if (auto* ne = dynamic_cast<const NetError*>(&e)) return ne->kind;
    if (dynamic_cast<const ParseError*>(&e)) return "ValueError";
    std::string w = e.what(); auto p = w.find(':');
    return p == std::string::npos ? w : w.substr(0, p);
}
static Json files_of(const std::string& dir) {
    Json o = Json::object();
    std::error_code ec;
    for (auto it = std::filesystem::recursive_directory_iterator(dir, ec); !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
        if (!it->is_regular_file()) continue;
        std::string raw = *fsu::read(it->path().string());
        auto t = gz::decompress(raw);
        o.set(std::filesystem::relative(it->path(), dir).string(), Json(t ? (utf8_valid(*t) ? *t : "RAWD:" + hex(*t)) : raw.compare(0, 2, "\x1f\x8b") == 0 ? "BADGZ" : "RAW:" + hex(raw)));
    }
    return o;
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
        std::string d = "/tmp/cc_cpp_plc/" + std::to_string(idx), folder = d + "/src";
        std::filesystem::remove_all(d); std::filesystem::create_directories(folder);
        const Json seeds = c.get("seeds");
        for (const auto& sd : seeds.items()) {
            std::string p = folder + "/" + sd.get("file").str(), how = sd.get("how").str(), data = sd.get("data").str();
            if (how == "gz") fsu::write(p, gz::compress(data));
            else if (how == "gzbytes") fsu::write(p, gz::compress(unhex(data)));
            else if (how == "trunc") { std::string z = gz::compress(data); fsu::write(p, z.substr(0, z.size() - 12)); }
            else fsu::write(p, data);
        }
        double clock = c.get("t0").number();
        std::vector<std::string> calls, logs; Json prog = Json::array();
        Inner inner(c, calls);
        auto mk = [&] { auto p = std::make_unique<CachedClient>(inner, folder, c.get("ttl").number()); p->now = [&] { return clock; }; p->log = [&](const std::string& t) { logs.push_back(t); }; return p; };
        auto cl = mk();
        Json res = Json::array();
        const Json ops = c.get("ops");
        for (const auto& op : ops.items()) {
            std::string m = op.at(0).str();
            Json r;
            try {
                if (m == "advance") clock += op.at(1).number();
                else if (m == "rewind") clock -= op.at(1).number();
                else if (m == "restart") cl = mk();
                else if (m == "refresh") {
                    int cnt = 0; std::function<bool()> cancel;
                    if (!op.at(2).is_null()) { long lim = static_cast<long>(op.at(2).number()); cancel = [&cnt, lim] { cnt++; return cnt > lim; }; }
                    r = Json(static_cast<int64_t>(cl->refresh(op.at(1).truthy(), [&](int a, int b, const std::string& n) { Json t = Json::array(); t.push(Json(static_cast<int64_t>(a))); t.push(Json(static_cast<int64_t>(b))); t.push(Json(n)); prog.push(t); }, cancel)));
                } else if (m == "bg") {
                    Json got = Json::array();
                    auto t = cl->refresh_in_background(op.at(1).truthy(), 0, [&](int n) { got.push(Json(static_cast<int64_t>(n))); });
                    t.join(); r = got;
                } else if (m == "forget") cl->forget();
                else if (m == "shared") r = cl->shared(op.at(1).str());
                else if (m == "has_copy") r = Json(cl->has_copy());
                else if (m == "steps") r = strs(cl->steps());
                else if (m == "block") { std::filesystem::remove_all(folder); fsu::write(folder, "x"); }
                else if (m == "unblock") { if (std::filesystem::is_regular_file(folder)) std::filesystem::remove(folder); }
                else if (m == "pass") {
                    std::string w = op.at(1).str();
                    if (w == "vod_info") r = cl->vod_info(Json(3)); else if (w == "series_info") r = cl->series_info(Json(4));
                    else if (w == "short_epg") r = cl->short_epg(Json(5), 2); else if (w == "epg_table") r = cl->epg_table(Json(6));
                    else r = Json(cl->live_url(Json(7), "ts"));
                }
                else if (m == "live_categories") r = cl->live_categories();
                else if (m == "vod_categories") r = cl->vod_categories();
                else if (m == "series_categories") r = cl->series_categories();
                else if (m == "live_streams") r = cl->live_streams(op.at(1));
                else if (m == "vod_streams") r = cl->vod_streams(op.at(1));
                else if (m == "series_list") r = cl->series_list(op.at(1));
                else throw std::runtime_error("unknown op " + m);
                Json ok = Json::object(); ok.set("ok", r); res.push(ok);
            } catch (const std::exception& e) { Json o = Json::object(); o.set("err", ename(e)); res.push(o); }
        }
        if (std::filesystem::is_regular_file(folder)) std::filesystem::remove(folder);
        Json o = Json::object();
        o.set("res", res); o.set("calls", strs(calls)); o.set("logs", strs(logs)); o.set("prog", prog);
        o.set("files", std::filesystem::is_directory(folder) ? files_of(folder) : Json::object());
        out.push(o);
    }
    std::puts(out.dump(true).c_str());
    return 0;
}
