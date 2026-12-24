// Runs the scenarios of make_recommend_cases.py through core/recommend.h.
#include <filesystem>
#include <fstream>
#include <sstream>
#include "../core/recommend.h"
using namespace arm;
using namespace arm::rec;

static Json sorted_json(const Json& in) {
    const Json j = in;
    if (j.is_object()) {
        std::vector<std::pair<std::string, Json>> m(j.members().begin(), j.members().end());
        std::sort(m.begin(), m.end(), [](auto& a, auto& b) { return a.first < b.first; });
        Json o = Json::object(); for (auto& kv : m) o.set(kv.first, sorted_json(kv.second)); return o;
    }
    if (j.is_array()) { Json a = Json::array(); for (const auto& x : j.items()) a.push(sorted_json(x)); return a; }
    return j;
}
static Json strs(const std::vector<std::string>& v) { Json a = Json::array(); for (auto& x : v) a.push(Json(x)); return a; }
static Json prof_json(const Profile& p) {
    Json o = Json::object(), pp = Json::object();
    for (auto& [f, d] : p.p) { Json x = Json::object(); for (auto& [t, v] : d) x.set(t, Json(v)); pp.set(f, x); }
    o.set("total", Json(p.total)); o.set("p", pp);
    return sorted_json(o);
}
static Json facets_json(const Facets& f) { Json o = Json::object(); for (auto& [k, v] : f) o.set(k, strs(v)); return o; }
static Json rd(const std::string& path) { std::ifstream f(path, std::ios::binary); if (!f) return Json(); std::stringstream ss; ss << f.rdbuf(); return Json(ss.str()); }

int main(int, char** argv) {
    std::ifstream f(argv[1]); std::stringstream ss; ss << f.rdbuf();
    auto parsed = Json::parse(ss.str());
    if (!parsed) return 2;
    const Json top = *parsed; Json out = Json::array();
    for (const auto& c : top.items()) {
        Json res = Json::array();
        std::string type = c.get("type").str();
        try {
            if (type == "taste") {
                double clk = c.get("now").number(), mono = 1000.0;
                MemorySettings st; st.set("k", c.get("init").str());
                bool allow = true;
                auto make = [&] { auto t = std::make_unique<Taste>(st, "k"); t->allowed = [&] { return allow; }; t->wall = [&] { return clk; }; t->mono = [&] { return mono; }; return t; };
                auto t = make();
                const Json ops = c.get("ops");
                for (const auto& op : ops.items()) {
                    std::string k = op.at(0).str();
                    Json r = Json::object(), v;
                    try {
                        if (k == "record") v = Json(t->record(op.at(1).str(), op.at(2), op.at(3), op.at(4).number(), op.at(5).str(), op.at(6).str(), op.at(7).is_null() ? std::nullopt : std::optional<double>(op.at(7).number()), op.at(8).truthy()));
                        else if (k == "clear") v = Json(t->clear(static_cast<long long>(op.at(1).number()), op.at(2).is_null() ? std::nullopt : std::optional<double>(op.at(2).number())));
                        else if (k == "fill_meta") { const Json tab = op.at(1); v = Json(t->fill_meta([&](const std::string& kind, const Json& id) { return tab.get(kind + ":" + py_str(id)); })); }
                        else if (k == "missing_meta") { v = Json::array(); for (auto& p : t->missing_meta()) v.push(strs({p.first, p.second})); }
                        else if (k == "seen") { v = Json::array(); for (auto& p : t->seen()) v.push(strs({p.first, p.second})); }
                        else if (k == "ready") v = Json(t->ready());
                        else if (k == "top_cats") v = strs(t->top_cats(op.at(1).str(), static_cast<int>(op.at(2).number())));
                        else if (k == "profile") v = prof_json(t->profile(op.at(1).is_null() ? std::nullopt : std::optional<double>(op.at(1).number()), op.at(2).is_null() ? "" : op.at(2).str()));
                        else if (k == "advance") { mono += op.at(1).number(); clk += op.at(1).number(); }
                        else if (k == "allow") allow = op.at(1).truthy();
                        else if (k == "reload") { t = make(); v = Json(static_cast<int>(t->entries.size())); }
                        else if (k == "rank") {
                            auto p = t->profile(std::nullopt, op.at(2).is_null() ? "" : op.at(2).str());
                            std::vector<Json> pool; { const Json pl = op.at(1); for (const auto& x : pl.items()) pool.push_back(x); }
                            auto [rows, unk] = rank(pool, p, t->seen(), [](const Json& r) { return r; }, static_cast<int>(op.at(3).number()), op.at(4).number());
                            Json a = Json::array(), b = Json::array(); for (auto& x : rows) a.push(x); for (auto& x : unk) b.push(x);
                            v = Json::array(); v.push(a); v.push(b);
                        }
                        r.set("ok", v);
                    } catch (const std::exception&) { r = Json::object(); r.set("err", Json(1)); }
                    res.push(r);
                }
                Json s = Json::object(); s.set("saved", Json(st.get("k"))); res.push(s);
                Json e = Json::object(), ea = Json::array(); for (auto& x : t->entries) ea.push(x); e.set("entries", ea); res.push(e);
            } else if (type == "pure") {
                const Json metas = c.get("metas"), ents = c.get("entries"), vals = c.get("values");
                std::vector<Json> mv, ev; for (const auto& m : metas.items()) mv.push_back(m); for (const auto& e : ents.items()) ev.push_back(e);
                for (auto& m : mv) {
                    Json o = Json::object(); o.set("facets", facets_json(facets(m))); o.set("countries", strs(countries(m))); o.set("source", strs(source(m))); o.set("has", Json(has_facets(m)));
                    Json r = Json::object(); r.set("ok", o); res.push(r);
                }
                for (auto& e : ev) { Json r = Json::object(); r.set("ok", Json(weight(e))); res.push(r); }
                for (const auto& v : vals.items()) { Json r = Json::object(); r.set("ok", strs(split_list(v))); res.push(r); }
                Profile p = build_profile(ev, 1790000000.0);
                { Json r = Json::object(); r.set("ok", prof_json(p)); res.push(r); }
                { Json r = Json::object(); r.set("ok", Json(has_taste(p))); res.push(r); }
                for (auto& m : mv) { auto sc = score_item(m, p); Json a = Json::array(); a.push(Json(sc.first)); a.push(Json(sc.second)); Json r = Json::object(); r.set("ok", a); res.push(r); }
            } else if (type == "cache") {
                auto dir = std::filesystem::temp_directory_path() / ("rcm" + std::to_string(rand()) + "_" + std::to_string(out.size()));
                std::filesystem::create_directories(dir);
                std::string path = (dir / "sub" / "meta.json").string();
                if (c.get("preload").truthy()) { std::filesystem::create_directories(dir / "sub"); std::ofstream(path) << "{\"p:movie:1\": {\"genre\": \"Drama\"}, \"p:movie:2\": 5, \"p:movie:3\": {\"cast\": \"x\"}}"; }
                auto mc = std::make_unique<MetaCache>(path);
                const Json ops = c.get("ops");
                for (const auto& op : ops.items()) {
                    std::string k = op.at(0).str(); Json v;
                    if (k == "put") mc->put(op.at(1).str(), op.at(2));
                    else if (k == "get") v = mc->get(op.at(1).str());
                    else if (k == "has") v = Json(mc->has(op.at(1).str()));
                    else { mc->save(); mc = std::make_unique<MetaCache>(path); v = Json(static_cast<int>(mc->items().size())); }
                    Json r = Json::object(); r.set("ok", v); res.push(r);
                }
                mc->save();
                Json r = Json::object(); r.set("file", std::filesystem::exists(path) ? rd(path) : Json()); res.push(r);
                std::filesystem::remove_all(dir);
            } else {
                auto dir = std::filesystem::temp_directory_path() / ("rcf" + std::to_string(rand()) + "_" + std::to_string(out.size()));
                std::filesystem::create_directories(dir);
                std::string path = (dir / "m.json").string();
                MetaCache mc(path); std::vector<int> idle;
                std::map<std::string, Json> tab;
                const Json batches = c.get("batches");
                for (const auto& b : batches.items()) { const Json bb = b; for (const auto& it : bb.items()) tab[it.get("k").str()] = it; }
                MetaFetcher fe([&](const Json& it) { if (tab[it.get("k").str()].get("fail").truthy()) throw std::runtime_error("no"); return it.get("meta"); }, mc, [](const Json& it) { return it.get("k").str(); });
                fe.on_idle = [&](int n) { idle.push_back(n); };
                fe.delay = 0;
                for (const auto& b : batches.items()) {
                    std::vector<Json> items; { const Json bb = b; for (const auto& it : bb.items()) items.push_back(it); }
                    { Json r = Json::object(); r.set("ok", Json(fe.submit(items, static_cast<int>(c.get("limit").number())))); res.push(r); }
                    fe.wait();
                    std::vector<std::string> failed, keys;
                    for (auto& kv : tab) { if (fe.failed(kv.first)) failed.push_back(kv.first); }
                    for (auto& kv : mc.items()) keys.push_back(kv.first);
                    std::sort(keys.begin(), keys.end());
                    Json a = Json::array(); a.push(strs(failed)); a.push(Json(fe.pending())); a.push(strs(keys));
                    Json ia = Json::array(); for (int n : idle) ia.push(Json(n)); a.push(ia);
                    Json r = Json::object(); r.set("ok", a); res.push(r);
                }
                Json r = Json::object(); r.set("file", std::filesystem::exists(path) ? rd(path) : Json()); res.push(r);
                std::filesystem::remove_all(dir);
            }
        } catch (const std::exception& e) { Json r = Json::object(); r.set("err", Json("x")); res.push(r); }
        out.push(res);
    }
    std::puts(out.dump(true).c_str());
    return 0;
}
