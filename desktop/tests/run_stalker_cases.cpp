// Runs the cases of make_stalker_cases.py through the C++ portal logic and prints {"ok": ...} / {"err": ...} per case.
#include <fstream>
#include <sstream>
#include "../core/stalker_logic.h"
using namespace arm;

static Json arr(const std::vector<Json>& v) { Json a = Json::array(); for (auto& x : v) a.push(x); return a; }
static std::vector<Json> vec(const Json& a) { return a.is_array() ? a.items() : std::vector<Json>{}; }
static std::string S(const Json& j) { return j.is_string() ? j.str() : ""; }
static Json strs(const std::vector<std::string>& v) { Json a = Json::array(); for (auto& x : v) a.push(Json(x)); return a; }
static Json opt(const std::optional<long long>& v) { return v ? Json(static_cast<int64_t>(*v)) : Json(); }

static Json run(const std::string& fn, const Json& a) {
    if (fn == "portal_endpoints") return strs(portal_endpoints(S(a.at(0))));
    if (fn == "api_base") return Json(api_base(S(a.at(0))));
    if (fn == "normalize_mac") return Json(normalize_mac(S(a.at(0))));
    if (fn == "strip_cmd") return Json(strip_cmd(a.at(0)));
    if (fn == "direct_url") return Json(direct_url(S(a.at(0))));
    if (fn == "st_text") return Json(st_text(a.at(0)));
    if (fn == "st_int") return Json(static_cast<int64_t>(st_int(a.at(0))));
    if (fn == "st_float") return Json(st_float(a.at(0)));
    if (fn == "st_flag") return Json(st_flag(a.at(0)));
    if (fn == "st_id") return st_id(a.at(0));
    if (fn == "numbers") return numbers_json(st_numbers(a.at(0)));
    if (fn == "b64") return Json(b64_encode(S(a.at(0))));
    if (fn == "utc_stamp") return opt(utc_stamp(a.at(0)));
    if (fn == "expiry") return opt(expiry(a.at(0)));
    if (fn == "local") return Json(st_local(a.at(0).integer()));
    if (fn == "hms") return Json(st_hms(a.at(0).integer()));
    if (fn == "container") return Json(st_container(a.at(0)));
    if (fn == "rating") return Json(st_rating(a.at(0)));
    if (fn == "episode_key") return Json(episode_key(S(a.at(0)), a.at(1).integer(), a.at(2).integer()));
    if (fn == "is_season") return Json(is_season(a.at(0), S(a.at(1))));
    if (fn == "is_episode") return Json(is_episode(a.at(0)));
    if (fn == "archive_days") return Json(static_cast<int64_t>(archive_days(a.at(0))));
    if (fn == "archive_address") return Json(archive_address(a.at(0)));
    if (fn == "archive_cmds") return strs(archive_cmds(a.at(0)));
    if (fn == "archive_rows") return arr(archive_rows(vec(a.at(0))));
    if (fn == "pick_programme") return pick_programme(vec(a.at(0)), a.at(1).number(), a.at(2).is_null() ? std::nullopt : std::optional<double>(a.at(2).number()));
    if (fn == "categories") return arr(st_categories(a.at(0)));
    if (fn == "live_rows") return arr(st_live_rows(PortalRoot{api_base(S(a.at(0)) + "/portal.php")}, a.at(1)));
    if (fn == "title_rows") return arr(st_title_rows(PortalRoot{api_base(S(a.at(0)) + "/portal.php")}, S(a.at(1)), S(a.at(2)), vec(a.at(3))));
    if (fn == "programmes") return arr(st_programmes(a.at(0), S(a.at(1))));
    if (fn == "series_info") {
        Json tree = a.at(4), known;
        DrillFn drill = [&](const std::string& season_id) { return vec(tree.get(season_id)); };
        Json r = st_series_info(PortalRoot{api_base(S(a.at(0)) + "/portal.php")}, S(a.at(1)), S(a.at(2)), a.at(3), drill, known);
        Json o = Json::object(); o.set("result", r); o.set("known", known); return o;
    }
    throw std::runtime_error("no such case: " + fn);
}

int main(int, char** argv) {
    std::ifstream f(argv[1]); std::stringstream ss; ss << f.rdbuf();
    Json cases = *Json::parse(ss.str());
    Json out = Json::array();
    for (size_t i = 0; i < cases.size(); i++) {
        const Json& c = cases.at(i);
        Json r = Json::object();
        try { r.set("ok", run(c.get_string("fn"), c.get("args"))); }
        catch (const std::exception&) { r.set("err", std::string("ERR")); }
        out.push(r);
    }
    std::printf("%s\n", out.dump().c_str());
}
