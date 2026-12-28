// Runs the scenarios of make_guideclass_cases.py through the C++ guide, against a scripted provider and a fake clock.
#include <filesystem>
#include <fstream>
#include <sstream>
#include "../core/epg_guide.h"
#include "../core/sha1.h"
using namespace arm;
using namespace arm::epg;
namespace fs = std::filesystem;

static std::string b64(const std::string& s) {
    static int T[256]; static bool init = false;
    if (!init) { for (int i = 0; i < 256; i++) T[i] = -1; const char* a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; for (int i = 0; i < 64; i++) T[static_cast<unsigned char>(a[i])] = i; init = true; }
    std::string o; int v = 0, bits = -8;
    for (unsigned char c : s) { if (T[c] < 0) continue; v = ((v & 0xFFFF) << 6) + T[c]; bits += 6; if (bits >= 0) { o += static_cast<char>((v >> bits) & 0xFF); bits -= 8; } }
    return o;
}
static std::string g(double v) { char b[32]; std::snprintf(b, sizeof b, "%g", v); return b; }

struct World : HttpTransport {
    Json feeds; std::vector<std::string>& log; double& mono;
    World(Json f, std::vector<std::string>& l, double& m) : feeds(std::move(f)), log(l), mono(m) {}
    HttpResponse get(const std::string&, const Params&, double, double) override { throw std::runtime_error("unused"); }
    HttpResponse send(const HttpRequest& rq) override {
        std::string q;
        for (const auto& kv : rq.params) { if (!q.empty()) q += "&"; q += kv.first + "=" + kv.second; }
        log.push_back("GET " + rq.url + "?" + q + " t=" + g(rq.connect_timeout) + "," + g(rq.read_timeout));
        Json f = feeds.get(rq.url);
        if (f.is_null()) f = feeds.get(rq.url.substr(0, rq.url.find('?')));
        HttpResponse r;
        if (f.is_null()) { r.status = 404; return r; }
        if (f.has("fail") && f.get("fail").truthy()) throw NetError(f.get("fail").str(), "boom");
        r.status = static_cast<int>(f.get("status").number());
        r.body = b64(f.get("body").str());
        if (r.status >= 400) return r;
        std::string cl = f.get("cl").str();
        long long total = cl == "len" ? static_cast<long long>(r.body.size()) : cl == "none" ? 0 : static_cast<long long>(r.body.size() / 3 + 1);
        if (rq.on_data) {
            long long got = 0;
            for (size_t i = 0; i < r.body.size(); i += 65536) {
                mono += f.get("dt").number();
                got += static_cast<long long>(std::min<size_t>(65536, r.body.size() - i));
                rq.on_data(got, total);
            }
        }
        return r;
    }
};

static std::string hex_sha(const std::string& s) { return sha1_hex(s); }
static Json summary(const GuideData& d) {
    Json by_id = Json::array();
    for (const auto& kv : d.by_id) {
        const CompactSchedule& s = *kv.second;
        std::string t, ds;
        for (size_t i = 0; i < s.size(); i++) { if (i) { t += '\x01'; ds += '\x01'; } t += s.title(i); ds += s.desc(i); }
        Json row = Json::array();
        row.push(Json(kv.first)); row.push(Json(static_cast<int64_t>(s.size())));
        row.push(s.size() ? Json(s.starts.front()) : Json()); row.push(s.size() ? Json(s.stops.back()) : Json());
        row.push(Json(hex_sha(t + "\x02" + ds)));
        by_id.push(row);
    }
    Json names = Json::array();
    for (const auto& kv : d.by_name) { Json p = Json::array(); p.push(Json(kv.first)); p.push(Json(kv.second)); names.push(p); }
    Json o = Json::object(); o.set("by_id", by_id); o.set("by_name", names);
    return o;
}
static bool ends_with(const std::string& s, const std::string& suf) { return s.size() >= suf.size() && s.compare(s.size() - suf.size(), suf.size(), suf) == 0; }
static Json listing(const std::string& d, std::map<std::string, double>& seen, double wall) {
    Json out = Json::object();
    std::vector<fs::path> names;
    for (const auto& e : fs::directory_iterator(d)) names.push_back(e.path());
    std::sort(names.begin(), names.end());
    for (const auto& p : names) {
        std::string f = p.filename().string();
        if (fs::is_directory(p)) {
            std::vector<std::string> in;
            for (const auto& e : fs::directory_iterator(p)) in.push_back(e.path().filename().string());
            std::sort(in.begin(), in.end());
            std::string j; for (size_t i = 0; i < in.size(); i++) { if (i) j += ","; j += in[i]; }
            out.set(f, Json("dir:" + j)); continue;
        }
        double m = *fsu::mtime(p.string());
        auto it = seen.find(f);
        if (it == seen.end() || it->second != m) { fsu::set_mtime(p.string(), wall); seen[f] = wall; m = wall; }
        std::string name = f;
        if (ends_with(f, ".pkl")) name = f.substr(0, f.size() - 4) + ".idx";
        else if (ends_with(f, ".armidx")) name = f.substr(0, f.size() - 7) + ".idx";
        std::string raw = *fsu::read(p.string());
        Json v = Json::array();
        if (ends_with(name, ".idx")) v.push(Json("idx"));
        else if (ends_with(name, ".xml")) {
            if (raw.size() >= 2 && raw[0] == '\x1f' && raw[1] == '\x8b') {
                try { v.push(Json("gz:" + hex_sha(gunzip_all(raw)))); } catch (const GuideError&) { v.push(Json("gz-bad")); }
            } else v.push(Json("plain:" + hex_sha(raw)));
        } else v.push(Json(hex_sha(raw)));
        v.push(Json(static_cast<int64_t>(std::llround(m))));
        out.set(name, v);
    }
    return out;
}
static std::string norm_msg(const std::string& m) {
    if (m.compare(0, 19, "EPG download failed") == 0) return "EPG download failed";
    if (m.compare(0, 10, "EPG source") == 0) return m.substr(0, m.find(" failed")) + " failed";
    return m;
}
static Json strs(const std::vector<std::string>& v) { Json a = Json::array(); for (auto& x : v) a.push(Json(x)); return a; }
static Json entries(const std::vector<Json>& v) { Json a = Json::array(); for (auto& x : v) a.push(x); return a; }

int main(int, char** argv) {
    std::ifstream f(argv[1]);
    std::stringstream ss; ss << f.rdbuf();
    auto cases = Json::parse(ss.str());
    if (!cases) { std::fprintf(stderr, "bad cases\n"); return 2; }
    const double W0 = 1790000000;
    Json all = Json::array();
    size_t n = 0;
    for (const auto& c : cases->items()) {
        std::string d = "/tmp/cc_epg_cpp/s" + std::to_string(n++);
        std::error_code ec; fs::remove_all(d, ec); fs::create_directories(d);
        double wall = W0, mono = 1000.0;
        std::vector<std::string> wlog, msgs; std::vector<int> prog;
        World world(c.get("feeds"), wlog, mono);
        std::string kind = c.get("kind").str();
        std::string epg = c.get("epg_after").str(), state_epg = epg;
        const Json items = c.get("items");
        int keep = static_cast<int>(c.get("keep").number()); bool desc = c.get("desc").truthy(); std::string extra = c.get("extra").str();
        std::map<std::string, double> seen;
        Json res = Json::array();
        std::string pid = c.get("pid").str();
        std::string cache = d + "/epg_" + pid + ".xml", idx = cache + ".armidx";
        std::unique_ptr<XmltvGuide> gd;
        auto build = [&] {
            Origin o;
            if (kind == "box") {
                o.has_epg_url = true;
                o.prepare = [&] { wlog.push_back("prepare"); };
                o.epg_url = [] { return std::string(); };
                Json own = c.get("own"); bool fail = c.get("own_fail").truthy();
                o.own_guide = [&wlog, own, fail](std::function<void(int)> progress) {
                    wlog.push_back("own");
                    if (fail) throw std::runtime_error("boom");
                    if (progress) progress(50);
                    return own.is_string() ? b64(own.str()) : std::string();
                };
            } else if (kind == "m3u" || kind == "nourl") {
                o.has_epg_url = true;
                o.prepare = [&] { wlog.push_back("prepare"); if (kind == "m3u") epg = state_epg; };
                o.epg_url = [&] { return kind == "m3u" ? epg : std::string(); };
            } else if (kind == "xtream") {
                o.server = c.get("server").str(); o.username = c.get("user").str(); o.password = c.get("pw").str(); o.session = &world;
            }
            if (kind == "m3u") epg = c.get("epg_before").str();
            gd = std::make_unique<XmltvGuide>(o, c.get("custom").str(), cache, &world, [&prog](int p) { prog.push_back(p); });
            gd->log = [&msgs](const std::string&, const std::string& m) { msgs.push_back(norm_msg(m)); };
            gd->wall = [&wall] { return wall; };
            gd->mono = [&mono] { return mono; };
            gd->set_trim(keep, desc, extra);
        };
        auto set_epg_state = [&] {};
        (void)set_epg_state;
        // the M3U client's address is what the scenario set before the guide asked for it
        build();
        const Json ops_j = c.get("ops");
        for (const auto& op : ops_j.items()) {
            std::string o = op.get("op").str();
            Json r;
            double W = wall;
            auto item = [&](const Json& i) { return items.at(static_cast<size_t>(i.number())); };
            if (o == "ensure") r = Json(gd->ensure_loaded(op.get("force").truthy()));
            else if (o == "advance") { wall += op.get("dt").number(); mono += op.get("dt").number(); }
            else if (o == "listings") r = entries(gd->listings_for(item(op.get("item")), static_cast<size_t>(op.get("limit").number())));
            else if (o == "now_for") { auto v = gd->now_for(item(op.get("item"))); if (v) { r = Json::array(); r.push(Json(v->title)); r.push(Json(v->percent)); } }
            else if (o == "current") r = gd->current_programme(item(op.get("item")));
            else if (o == "programmes_in") {
                Json k = op.get("keep");
                std::function<bool(std::string_view)> keepf;
                if (k.is_string()) { std::string kk = k.str(); keepf = [kk](std::string_view t) { return t.find(kk) != std::string_view::npos; }; }
                r = entries(gd->programmes_in(item(op.get("item")), W + op.get("lo").number(), W + op.get("hi").number(), keepf));
            }
            else if (o == "past") r = entries(gd->past_programmes(item(op.get("item")), static_cast<int>(op.get("days").number())));
            else if (o == "search") {
                std::vector<Json> its;
                const Json its_j = op.get("items");
                for (const auto& i : its_j.items()) its.push_back(item(i));
                r = entries(gd->search(its, op.get("q").str(), W + op.get("lo").number(), W + op.get("hi").number(), static_cast<size_t>(op.get("limit").number())));
            }
            else if (o == "runs_out") r = Json(gd->runs_out_soon(op.get("at").is_null() ? std::nullopt : std::optional<double>(W + op.get("at").number())));
            else if (o == "stale") r = Json(gd->stale(op.get("at").is_null() ? std::nullopt : std::optional<double>(W + op.get("at").number())));
            else if (o == "restart") build();
            else if (o == "clear") gd->clear_cache();
            else if (o == "settings") { keep = static_cast<int>(op.get("keep").number()); desc = op.get("desc").truthy(); extra = op.get("extra").str(); gd->set_trim(keep, desc, extra); }
            else if (o == "index") {
                if (fsu::exists(idx)) {
                    std::string raw = *fsu::read(idx), dd = op.get("do").str();
                    if (dd == "delete") fsu::remove(idx);
                    else if (dd == "corrupt") { std::string j; for (int i = 0; i < 5; i++) j += "garbage"; fsu::write(idx, j); }
                    else if (dd == "truncate") fsu::write(idx, raw.substr(0, raw.size() / 2));
                    else { double t = fsu::exists(cache) ? *fsu::mtime(cache) - 5 : W - 5; fsu::set_mtime(idx, t); seen[fs::path(idx).filename().string()] = t; }
                }
            }
            else if (o == "cache") {
                std::string dd = op.get("do").str();
                auto stamp = [](double t) { std::time_t tt = static_cast<std::time_t>(t); std::tm tm{}; gmtime_r(&tt, &tm); char b[32]; std::strftime(b, sizeof b, "%Y%m%d%H%M%S", &tm); return std::string(b); };
                if (dd == "delete") { if (fsu::exists(cache)) fsu::remove(cache); }
                else if (dd == "corrupt") { std::string j = "\x1f\x8b"; for (int i = 0; i < 5; i++) j += "junk"; fsu::write(cache, j); }
                else if (dd == "plain") fsu::write(cache, "<tv><channel id=\"ch0.tv\"><display-name>BBC One</display-name></channel><programme start=\"" + stamp(W - 3600) + " +0000\" stop=\"" + stamp(W + 3600) + " +0000\" channel=\"ch0.tv\"><title>Plain</title></programme></tv>");
                else if (dd == "empty") fsu::write(cache, "");
                else if (fsu::exists(cache)) { fsu::set_mtime(cache, W + 100); seen[fs::path(cache).filename().string()] = W + 100; }
            }
            else if (o == "feed") world.feeds.set(op.get("url").str(), op.get("spec"));
            else if (o == "prune") {
                for (const char* nm : {"epg_zz.xml", "epg_zz.xml.pkl", "epg_qq.xml", "epg_qq.xml.pkl", "epg_x.xml.part", "lists_zz.json", "lists_p1.json", "other.txt"}) fsu::write(d + "/" + nm, "x");
                fs::create_directories(d + "/lists_zz.d"); fsu::write(d + "/lists_zz.d/f", "x");
                std::vector<std::string> keepids;
                const Json keep_j = op.get("keep");
                for (const auto& k : keep_j.items()) keepids.push_back(k.str());
                keepids.push_back("qq");
                r = Json(static_cast<int64_t>(prune_epg_caches(d, keepids)));
            }
            else if (o == "url") r = Json(gd->effective_url());
            else if (o == "epg") { state_epg = op.get("url").str(); if (kind == "m3u") epg = state_epg; }
            Json row = Json::object();
            row.set("op", Json(o)); row.set("r", r);
            row.set("loaded", Json(gd->is_loaded())); row.set("failed", Json(gd->failed()));
            auto ea = gd->ends_at(); row.set("ends", ea ? Json(*ea) : Json());
            row.set("last_try", Json(gd->last_try()));
            row.set("sum", summary(*gd->snapshot()));
            row.set("files", listing(d, seen, wall));
            res.push(row);
        }
        Json sc = Json::object();
        sc.set("ops", res); sc.set("log", strs(wlog));
        Json pg = Json::array(); for (int p : prog) pg.push(Json(static_cast<int64_t>(p)));
        sc.set("progress", pg); sc.set("msgs", strs(msgs));
        all.push(sc);
    }
    std::puts(all.dump(true).c_str());
    return 0;
}
