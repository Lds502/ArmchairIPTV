// Runs the scenarios of make_guide_cases.py through the C++ Catalog (part 2: the guide).
#include <fstream>
#include <map>
#include <sstream>
#include "../core/catalog.h"
using namespace arm;

static std::string rep(const Json& v) { return v.is_null() ? "*" : py_str(v); }

struct Fake : CatalogClient {
    Json d; std::vector<std::string>& log;
    Fake(Json data, std::vector<std::string>& l) : d(std::move(data)), log(l) {}
    void chk(const std::string& name, const std::string& arg) {
        log.push_back(name + "(" + arg + ")");
        const Json fails = d.get("fail");
        for (const auto& f : fails.items()) if (f.str() == name) throw ClientError("RuntimeError", "boom");
    }
    Json live_categories() override { return Json::array(); }
    Json live_streams(const Json& cat) override { chk("live_streams", rep(cat)); return d.get("live_streams"); }
    Json vod_categories() override { return Json::array(); }
    Json series_categories() override { return Json::array(); }
    Json vod_streams(const Json&) override { return Json::array(); }
    Json series_list(const Json&) override { return Json::array(); }
    Json vod_info(const Json&) override { return Json::object(); }
    Json series_info(const Json&) override { return Json::object(); }
    std::string live_url(const Json&, const std::string&) override { return ""; }
    std::string vod_url(const Json&, const Json&) override { return ""; }
    std::string episode_url(const Json&, const Json&) override { return ""; }
    void refetch_after(double) override {}
    Json short_epg(const Json& i, int limit) override {
        chk("short_epg", py_str(i) + "," + std::to_string(limit));
        const Json m = d.get("short"); const Json* p = m.find(py_str(i)); return p ? *p : Json::array();
    }
    Json epg_table(const Json& i) override {
        chk("epg_table", rep(i));
        const Json m = d.get("table"); const Json* p = m.find(py_str(i)); return p ? *p : Json::array();
    }
    std::vector<std::string> timeshift_urls(const Json& i, const NaiveTime& dt, long long mins) override {
        char us[16]; std::snprintf(us, sizeof us, "%06d", dt.us);
        chk("timeshift", py_str(i) + "," + dt.format("%Y-%m-%d:%H-%M-%S") + "." + us + "," + std::to_string(mins));
        return {"ts://" + py_str(i) + "/" + dt.format("%Y-%m-%d:%H-%M") + "/" + std::to_string(mins),
                "php://" + py_str(i) + "/" + std::to_string(static_cast<long long>(dt.timestamp())) + "/" + std::to_string(mins), "extra"};
    }
};

struct FakeSched : Schedule {
    std::vector<double> starts, stops; std::vector<std::string> titles, descs;
    size_t size() const override { return starts.size(); }
    double start(size_t i) const override { return starts[i]; }
    double stop(size_t i) const override { return stops[i]; }
    std::string_view title(size_t i) const override { return titles[i]; }
    std::string_view desc(size_t i) const override { return descs[i]; }
};
struct Xml : XmltvSource {
    Json x; std::vector<FakeSched> sched; double clk_ = 0; const double* clock = nullptr;
    explicit Xml(const Json& d, const double* c) : x(d.get("xml")), clock(c) {
        const Json sc = x.get("scheds");
        for (const auto& s : sc.items()) {
            FakeSched o;
            const Json a = s.get("starts"), b = s.get("stops"), t = s.get("titles"), ds = s.get("descs");
            for (const auto& v : a.items()) o.starts.push_back(v.number());
            for (const auto& v : b.items()) o.stops.push_back(v.number());
            for (const auto& v : t.items()) o.titles.push_back(v.str());
            for (const auto& v : ds.items()) o.descs.push_back(v.str());
            sched.push_back(o);
        }
    }
    bool failing(const char* name) { const Json f = x.get("fail"); for (const auto& v : f.items()) if (v.str() == name) return true; return false; }
    bool ensure_loaded() override { if (failing("ensure_loaded")) throw std::runtime_error("boom"); return x.get("loaded").truthy(); }
    const Schedule* sched_for(const Json& item) override {
        Json id = item.get("epg_channel_id");
        if (!id.is_string()) return nullptr;
        const Json chan = x.get("chan"); const Json* p = chan.find(id.str());
        return p ? &sched[static_cast<size_t>(p->number())] : nullptr;
    }
    Json entry(const Schedule& s, size_t i) override {
        Json e = Json::object();
        e.set("title", std::string(s.title(i))); e.set("description", std::string(s.desc(i))); e.set("start_timestamp", s.start(i)); e.set("stop_timestamp", s.stop(i));
        return e;
    }
    double max_prog_secs() override { return x.get("max").number(); }
    Json current_programme(const Json& item) override {
        const Schedule* s = sched_for(item);
        if (!s) return Json();
        for (size_t i = 0; i < s->size(); i++)
            if (s->start(i) <= *clock && *clock < s->stop(i)) { Json o = Json::object(); o.set("title", std::string(s->title(i))); o.set("start_timestamp", s->start(i)); return o; }
        return Json();
    }
    std::vector<Json> programmes_in(const Json& item, double lo, double hi) override {
        if (failing("programmes_in")) throw std::runtime_error("boom");
        std::vector<Json> out;
        const Schedule* s = sched_for(item);
        if (s) for (size_t i = 0; i < s->size(); i++) if (s->stop(i) > lo && s->start(i) < hi) out.push_back(entry(*s, i));
        return out;
    }
};

static Json resolve(const Json& a) { if (a.is_object() && a.size() == 1 && a.has("$chan")) return chan_of(a.get("$chan")); return a; }
static Json strs(const std::vector<std::string>& v) { Json a = Json::array(); for (auto& x : v) a.push(Json(x)); return a; }
static Json optnum(const std::optional<double>& v) { return v ? Json(*v) : Json(); }

int main(int, char** argv) {
    std::ifstream f(argv[1]);
    std::stringstream ss; ss << f.rdbuf();
    auto cases = Json::parse(ss.str());
    if (!cases) { std::fprintf(stderr, "bad cases\n"); return 2; }
    Json out = Json::array();
    for (const auto& c : cases->items()) {
        std::vector<std::string> log, notes;
        double clk = c.get("t0").number();
        Fake fk(c.get("data"), log);
        Catalog cat(fk);
        cat.clock = [&] { return clk; };
        cat.sleep = [&](double s) { log.push_back("sleep(" + py_float_repr(s) + ")"); clk += s; };
        cat.note = [&](const std::string& t) { notes.push_back(t); };
        Json es = c.get("epg_shift"), as = c.get("auto_shift"), so = c.get("server_offset");
        if (!es.is_null()) cat.epg_shift = es.number();
        if (!as.is_null()) cat.auto_shift = as.number();
        if (!so.is_null()) cat.server_offset = so.number();
        Xml xml(c.get("data"), &clk);
        if (c.get("has_xml").truthy()) cat.xmltv = &xml;
        cat.on_shift = [&](double s) { log.push_back("on_shift(" + py_float_repr(s) + ")"); };
        Json res = Json::array();
        const Json ops = c.get("ops");
        for (const auto& op : ops.items()) {
            std::string m = op.at(0).str();
            std::vector<Json> a;
            for (size_t i = 1; i < op.size(); i++) a.push_back(resolve(op.at(i)));
            Json r;
            try {
                if (m == "advance") clk += a[0].number();
                else if (m == "now_next") r = cat.now_next(a[0]);
                else if (m == "week_progs") r = cat.week_progs(a[0]);
                else if (m == "archive_days") r = Json(static_cast<int64_t>(cat.archive_days(a[0])));
                else if (m == "catchup_urls") r = strs(cat.catchup_urls(a[0], a[1].number(), a[2].number()));
                else if (m == "search_guide") r = cat.search_guide(a[0].str(), static_cast<size_t>(a[1].number()), a[2].boolean());
                else if (m == "xmltv_shift") { auto v = cat.xmltv_shift(); r = optnum(v); }
                else if (m == "start_detect") cat.start_detect();
                else if (m == "guide_shift") { std::vector<std::pair<double, double>> fl; for (const auto& p : a[0].items()) fl.push_back({p.at(0).number(), p.at(1).number()}); r = Json(cat.guide_shift(fl)); }
                else if (m == "warm_search") cat.warm_search();
                else if (m == "live_index_names") { r = Json::array(); for (const auto& e : *cat.live_index()) r.push(Json(e.name)); }
                else throw std::runtime_error("unknown op " + m);
                Json ok = Json::object(); ok.set("ok", r); res.push(ok);
            } catch (const std::exception& e) { Json o = Json::object(); o.set("err", std::string(e.what())); res.push(o); }
        }
        Json o = Json::object();
        Json sh = Json::array(); sh.push(optnum(cat.epg_shift)); sh.push(optnum(cat.auto_shift)); sh.push(Json(cat.detecting));
        o.set("res", res); o.set("calls", strs(log)); o.set("notes", strs(notes)); o.set("shifts", sh);
        out.push(o);
    }
    std::puts(out.dump(true).c_str());
    return 0;
}
