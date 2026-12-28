// Runs a scenario file (see /tmp/dope/make_scenario.py) against the C++ stores and prints the saved settings and each
// operation's result as JSON, in the same layout the Python version prints, so the two can be compared.
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include "../core/privacy.h"
using namespace arm;

static std::string id_str(const Json& j) { return j.is_string() ? j.str() : j.dump(); }
static Json strs(const std::vector<std::string>& v) { Json a = Json::array(); for (auto& s : v) a.push(s); return a; }
static Json set_json(const std::set<std::string>& v) { Json a = Json::array(); for (auto& s : v) a.push(s); return a; }
static Json list_json(const std::vector<Json>& v) { Json a = Json::array(); for (auto& s : v) a.push(s); return a; }
static Json arg(const Json& a, size_t i) { return i < a.size() ? a.items()[i] : Json(); }
static std::vector<Json> jlist(const Json& j) { return j.is_array() ? j.items() : std::vector<Json>{}; }

int main(int, char** argv) {
    std::ifstream in(argv[1]);
    std::stringstream ss; ss << in.rdbuf();
    auto sc = Json::parse(ss.str());
    if (!sc) { std::fprintf(stderr, "bad scenario\n"); return 2; }
    MemorySettings s;
    const Json settings0 = sc->get("settings");
    const Json ops0 = sc->get("ops");
    for (const auto& kv : settings0.members()) s.set(kv.first, kv.second.is_string() ? kv.second.str() : kv.second.dump());
    std::map<std::string, std::unique_ptr<FavoriteStore>> favs;
    std::map<std::string, std::unique_ptr<HistoryStore>> hists;
    std::map<std::string, std::unique_ptr<Overrides>> ovs;
    std::unique_ptr<PlaylistStore> pl;
    std::unique_ptr<ParentalControl> par;
    Json results = Json::array();
    for (const auto& op : ops0.items()) {
        std::string st = op.get_string("s"), m = op.get_string("m"), k = op.get_string("k"), ik = op.get_string("i");
        Json a = op.get("a"), kw = op.get("kw");
        Json r;
        if (st == "fav") {
            auto& f = favs[k + "/" + ik];
            if (!f) f = std::make_unique<FavoriteStore>(s, k, ik);
            if (m == "group_names") r = strs(f->group_names());
            else if (m == "custom_groups") r = strs(f->custom_groups());
            else if (m == "items") {
                std::optional<std::string> g; Json g0 = arg(a, 0);
                if (g0.is_string()) g = g0.str();
                std::set<std::string> ex; for (auto& e : jlist(arg(a, 1))) ex.insert(e.str());
                r = list_json(f->items(g, ex));
            }
            else if (m == "is_favorite") r = f->is_favorite(arg(a, 0));
            else if (m == "groups_for") r = strs(f->groups_for(arg(a, 0)));
            else if (m == "locked_groups") r = set_json(f->locked_groups());
            else if (m == "is_locked") r = f->is_locked(arg(a, 0).str());
            else if (m == "group_color") r = f->group_color(arg(a, 0).str());
            else if (m == "add") f->add(arg(a, 0).str(), arg(a, 1));
            else if (m == "remove") { std::optional<std::string> g; if (arg(a, 1).is_string()) g = arg(a, 1).str(); f->remove(arg(a, 0), g); }
            else if (m == "move") { std::optional<std::string> g; if (arg(a, 2).is_string()) g = arg(a, 2).str(); f->move(jlist(arg(a, 0)), arg(a, 1).str(), g); }
            else if (m == "reorder") f->reorder(arg(a, 0).str(), jlist(arg(a, 1)));
            else if (m == "ensure_group") f->ensure_group(arg(a, 0).str());
            else if (m == "rename_group") f->rename_group(arg(a, 0).str(), arg(a, 1).str());
            else if (m == "set_group_locked") f->set_group_locked(arg(a, 0).str(), arg(a, 1).boolean());
            else if (m == "set_group_color") f->set_group_color(arg(a, 0).str(), kw);
            else if (m == "remove_group") f->remove_group(arg(a, 0).str());
            else { std::fprintf(stderr, "unknown fav op %s\n", m.c_str()); return 3; }
        } else if (st == "hist") {
            auto& h = hists[k];
            if (!h) h = std::make_unique<HistoryStore>(s, k);
            if (m == "items") r = list_json(h->items());
            else if (m == "add") h->add(arg(a, 0).str(), arg(a, 1), arg(a, 2), arg(a, 3), arg(a, 4).str(), arg(a, 5));
            else if (m == "remove") h->remove(arg(a, 0), arg(a, 1).str());
            else if (m == "clear") h->clear();
            else if (m == "clear_kind") { std::set<std::string> ks; for (auto& e : jlist(arg(a, 0))) ks.insert(e.str()); h->clear_kind(ks); }
            else { std::fprintf(stderr, "unknown hist op %s\n", m.c_str()); return 3; }
        } else if (st == "pl") {
            if (!pl) pl = std::make_unique<PlaylistStore>(s);
            if (m == "playlists") r = list_json(pl->playlists());
            else if (m == "active") { auto* p = pl->active(); if (p) r = *p; }
            else if (m == "get") { auto* p = pl->get(arg(a, 0).str()); if (p) r = *p; }
            else if (m == "add") r = pl->add(arg(a, 0));
            else if (m == "update") pl->update(arg(a, 0).str(), kw);
            else if (m == "remove") pl->remove(arg(a, 0).str());
            else if (m == "set_active") pl->set_active(arg(a, 0).str());
            else if (m == "reorder") { std::vector<std::string> v; for (auto& e : jlist(arg(a, 0))) v.push_back(e.str()); pl->reorder(v); }
            else if (m == "export_data") r = pl->export_data();
            else if (m == "import_data") { auto n = pl->import_data(arg(a, 0)); if (n) r = *n; else { r = Json::object(); r.set("error", "ValueError"); } }
            else { std::fprintf(stderr, "unknown pl op %s\n", m.c_str()); return 3; }
        } else if (st == "par") {
            if (!par) par = std::make_unique<ParentalControl>(s);
            if (m == "has_pin") r = par->has_pin();
            else if (m == "verify") r = par->verify(arg(a, 0).str());
            else if (m == "clear_pin") par->clear_pin();
            else { std::fprintf(stderr, "unknown par op %s\n", m.c_str()); return 3; }
        } else if (st == "cat" || st == "chan") {
            auto& o = ovs[k];
            if (!o) o = std::make_unique<Overrides>(s, k);
            if (m == "get") r = o->get(arg(a, 0).str(), id_str(arg(a, 1)));
            else if (m == "display_name") r = o->display_name(arg(a, 0).str(), id_str(arg(a, 1)), arg(a, 2).str());
            else if (m == "is_hidden") r = o->is_hidden(arg(a, 0).str(), id_str(arg(a, 1)));
            else if (m == "is_locked") r = o->is_locked(arg(a, 0).str(), id_str(arg(a, 1)));
            else if (m == "excluded_ids") r = set_json(o->excluded_ids(arg(a, 0).str(), a.size() > 1 ? arg(a, 1).boolean() : true));
            else if (m == "update") o->update(arg(a, 0).str(), id_str(arg(a, 1)), kw);
            else if (m == "has_overrides") r = o->has_overrides(arg(a, 0).str());
            else if (m == "anything_hidden") r = o->anything_hidden();
            else if (m == "anything_renamed") r = o->anything_renamed(arg(a, 0).str());
            else if (m == "reset_mode") o->reset_mode(arg(a, 0).str());
            else { std::fprintf(stderr, "unknown override op %s\n", m.c_str()); return 3; }
        } else if (st == "priv") {
            if (m == "set_private") private_viewing() = arg(a, 0).boolean();
            else if (m == "clear_recent") {
                auto& h = hists[op.get_string("hk")];
                if (!h) h = std::make_unique<HistoryStore>(s, op.get_string("hk"));
                auto c = clear_recent(s, s, *h, static_cast<int>(arg(a, 0).integer()), a.size() > 1 ? arg(a, 1).boolean() : true,
                                      a.size() > 2 ? arg(a, 2).boolean() : true, a.size() > 3 ? arg(a, 3).boolean() : true);
                r = Json::object(); r.set("channels", c["channels"]); r.set("titles", c["titles"]); r.set("positions", c["positions"]);
            } else { std::fprintf(stderr, "unknown priv op %s\n", m.c_str()); return 3; }
        }
        results.push(r);
    }
    Json out = Json::object(), sj = Json::object();
    for (const auto& kv : s.m_) sj.set(kv.first, kv.second);
    out.set("settings", sj);
    out.set("results", results);
    std::cout << out.dump() << "\n";
}
