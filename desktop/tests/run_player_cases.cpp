// Runs the calls of make_player_cases.py through core/player_logic.h.
#include <fstream>
#include <sstream>
#include <set>
#include "../core/player_logic.h"
using namespace arm;
static Json strs(const std::vector<std::string>& v) { Json a = Json::array(); for (auto& x : v) a.push(Json(x)); return a; }
int main(int, char** argv) {
    std::ifstream f(argv[1]); std::stringstream ss; ss << f.rdbuf();
    auto parsed = Json::parse(ss.str());
    if (!parsed) return 2;
    const Json top = *parsed; Json out = Json::array();
    for (const auto& c : top.items()) {
        std::string fn = c.at(0).str();
        auto a = [&](size_t i) { return c.at(i + 1); };
        Json r = Json::object();
        try {
            Json v;
            if (fn == "track_label") v = Json(track_label(a(0), static_cast<int>(a(1).number())));
            else if (fn == "record_name") v = Json(record_name(a(0).str(), a(1).number()));
            else if (fn == "make_badges") v = strs(make_badges(a(0), a(1), a(2), a(3).str()));
            else if (fn == "choose_player") { auto p = choose_player(a(0).str(), a(1).truthy(), a(2).truthy()); v = Json::array(); v.push(Json(p.first)); v.push(Json(p.second)); }
            else if (fn == "snap_fps") v = Json(snap_fps(a(0).number()));
            else if (fn == "stream_info_rows") { v = Json::array(); for (auto& x : stream_info_rows(a(0))) v.push(x); }
            else if (fn == "external_players") {
                std::set<std::string> have, fp; { const Json h = a(0), p = a(1); for (const auto& x : h.items()) have.insert(x.str()); for (const auto& x : p.items()) fp.insert(x.str()); }
                v = Json::array();
                for (auto& p : external_players([&](const std::string& n) { return have.count(n) > 0; }, [&](const std::string& n) { return fp.count(n) > 0; })) {
                    Json o = Json::object(); o.set("name", Json(p.name)); o.set("cmd", strs(p.cmd)); v.push(o);
                }
            }
            else if (fn == "default_hwdec") {
                Machine m; std::string env = a(1).is_string() ? a(1).str() : "";
                if (a(1).is_string()) m.env_hwdec = env.c_str();
                m.is_windows = a(2).truthy(); m.nvidia_driver = a(3).truthy(); m.vaapi_device = a(4).truthy();
                v = Json(default_hwdec(a(0).str(), m));
            }
            else if (fn == "track_options") { v = Json::array(); for (auto& x : track_options(a(0), a(1).str())) v.push(x); }
            else throw std::runtime_error("unknown");
            r.set("ok", v);
        } catch (const std::exception&) { r.set("err", Json(1)); }
        out.push(r);
    }
    std::puts(out.dump(true).c_str());
    return 0;
}
