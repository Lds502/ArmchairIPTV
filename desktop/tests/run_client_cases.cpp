// Runs the cases in a JSON file through the C++ client logic and prints the results as JSON, the same shape as run_py_client.py.
#include <cstdio>
#include <fstream>
#include <sstream>
#include "../core/client_logic.h"
using namespace arm;

static Json strs(const std::vector<std::string>& v) { Json a = Json::array(); for (auto& s : v) a.push(Json(s)); return a; }
static Json link_json(const std::optional<ProviderLink>& l) {
    if (!l) return Json();
    Json a = Json::array();
    a.push(Json(l->kind)); a.push(Json(l->server)); a.push(Json(l->username)); a.push(Json(l->password));
    return a;
}
static std::string S(const Json& j) { return j.is_string() ? j.str() : ""; }

int main(int, char** argv) {
    std::ifstream f(argv[1]); std::stringstream ss; ss << f.rdbuf();
    Json cases = *Json::parse(ss.str());
    Json out = Json::array();
    for (size_t ci = 0; ci < cases.size(); ci++) {
        const Json& c = cases.at(ci);
        std::string kind = c.get_string("kind");
        if (kind == "xtream") {
            const Json& a = c.get("args");
            XtreamAddress x(S(a.at(0)), S(a.at(1)), S(a.at(2)));
            Json res = Json::array(); res.push(Json(x.server));
            const Json& calls = c.get("calls");
            for (size_t i = 0; i < calls.size(); i++) {
                const Json& k = calls.at(i); std::string m = S(k.at(0));
                if (m == "live_url") res.push(Json(x.live_url(S(k.at(1)), S(k.at(2)))));
                else if (m == "vod_url") res.push(Json(x.vod_url(S(k.at(1)), S(k.at(2)))));
                else if (m == "episode_url") res.push(Json(x.episode_url(S(k.at(1)), S(k.at(2)))));
                else res.push(strs(x.timeshift_urls(S(k.at(1)), static_cast<std::time_t>(k.at(2).integer()), static_cast<int>(k.at(3).integer()))));
            }
            out.push(res);
        } else if (kind == "m3u") {
            M3UPlaylist m; m.parse(c.get_string("text"));
            std::time_t now = static_cast<std::time_t>(c.get("now").integer());
            Json res = Json::array();
            const Json& calls = c.get("calls");
            for (size_t i = 0; i < calls.size(); i++) {
                const Json& k = calls.at(i); std::string n = S(k.at(0));
                if (n == "channels") { Json a = Json::array(); for (auto& ch : m.channels) a.push(ch); res.push(a); }
                else if (n == "epg_url") res.push(Json(m.epg_url));
                else if (n == "live_categories") { Json a = Json::array(); for (auto& r : m.live_categories()) a.push(r); res.push(a); }
                else if (n == "live_streams") { Json a = Json::array(); std::optional<std::string> cat; if (k.at(1).is_string()) cat = k.at(1).str(); for (auto& r : m.live_streams(cat)) a.push(r); res.push(a); }
                else if (n == "live_url") res.push(Json(m.live_url(S(k.at(1)))));
                else res.push(strs(m.timeshift_urls(S(k.at(1)), static_cast<std::time_t>(k.at(2).integer()), static_cast<int>(k.at(3).integer()), now)));
            }
            out.push(res);
        } else {
            std::string n = c.get_string("name"); const Json& a = c.get("args");
            if (n == "parse_xtream_url") {
                auto p = parse_xtream_url(S(a.at(0)));
                if (!p) out.push(Json()); else { Json r = Json::array(); r.push(Json(p->server)); r.push(Json(p->username)); r.push(Json(p->password)); out.push(r); }
            } else if (n == "detect_provider_link") out.push(link_json(detect_provider_link(S(a.at(0)))));
            else if (n == "dropped_playlist") {
                std::vector<std::string> v; const Json& l = a.at(0); for (size_t i = 0; i < l.size(); i++) v.push_back(S(l.at(i)));
                out.push(link_json(dropped_playlist(v)));
            } else if (n == "b64") out.push(Json(b64_text(S(a.at(0)))));
            else {
                auto s = epg_time(a.at(0), "start_timestamp", "start"), e = epg_time(a.at(0), "stop_timestamp", "end");
                Json r = Json::array(); r.push(s ? Json(*s) : Json()); r.push(e ? Json(*e) : Json()); out.push(r);
            }
        }
    }
    std::printf("%s\n", out.dump().c_str());
}
