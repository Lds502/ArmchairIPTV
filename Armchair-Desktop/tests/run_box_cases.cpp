// Runs the cases of make_box_cases.py through the C++ box-source logic and prints {"ok": ...} / {"err": ...} per case.
#include <fstream>
#include <sstream>
#include "../core/box_logic.h"
using namespace arm;

static Json arr(const std::vector<Json>& v) { Json a = Json::array(); for (auto& x : v) a.push(x); return a; }
static std::vector<Json> vec(const Json& a) { return a.is_array() ? a.items() : std::vector<Json>{}; }
static std::string S(const Json& j) { return j.is_string() ? j.str() : ""; }
static BoxAddress addr(const Json& server, const Json& user, const Json& pw, const Json& opts, int port) {
    BoxAddress b; b.server = normalize_server(S(server), port); b.user = py_strip(S(user)); b.password = S(pw); b.options.opts = opts; return b;
}
static E2Items items_of(const Json& a) { E2Items o; for (auto& x : vec(a)) o.push_back({S(x.at(0)), S(x.at(1))}); return o; }
static Json bools(bool b) { return Json(b); }

static Json run(const std::string& fn, const Json& a) {
    if (fn == "clean_text") return Json(clean_text(a.at(0), a.size() > 1 && a.at(1).truthy()));
    if (fn == "stable_ids") { std::set<int64_t> t; Json o = Json::array(); for (auto& k : vec(a.at(0))) o.push(Json(stable_id(S(k), t))); return o; }
    if (fn == "normalize_server") return Json(normalize_server(S(a.at(0)), static_cast<int>(a.at(1).integer())));
    if (fn == "with_login") return Json(with_login(S(a.at(0)), S(a.at(1)), S(a.at(2))));
    if (fn == "xmltv_time") return Json(xmltv_time(a.at(0).integer()));
    if (fn == "number") return Json(static_cast<int64_t>(box_number(a.at(0))));
    if (fn == "day") return Json(day_of(a.at(0).integer()));
    if (fn == "build_xmltv") {
        std::vector<std::pair<std::string, std::string>> chs;
        for (auto& c : vec(a.at(0))) chs.push_back({S(c.at(0)), S(c.at(1))});
        return Json(build_xmltv(chs, vec(a.at(1))));
    }
    if (fn == "take" || fn == "guide") {
        auto cat = box_take(vec(a.at(0)), fn == "take" ? vec(a.at(1)) : std::vector<Json>{}, "box_channels");
        if (fn == "guide") { Json o = Json::array(); for (auto& p : guide_channels(cat.by_id)) { Json t = Json::array(); t.push(Json(p.first)); t.push(Json(p.second)); o.push(t); } return o; }
        Json o = Json::object(); o.set("rows", arr(cat.rows)); o.set("by_id", arr(cat.by_id)); o.set("recs", arr(cat.recs)); return o;
    }
    if (fn == "ref_fields") { Json o = Json::array(); for (auto& f : ref_fields(S(a.at(0)))) o.push(Json(f)); return o; }
    if (fn == "ref_flags") return Json(static_cast<int64_t>(ref_flags(S(a.at(0)))));
    if (fn == "is_marker") return Json(is_marker(S(a.at(0))));
    if (fn == "is_bouquet") return Json(is_bouquet(S(a.at(0))));
    if (fn == "iptv_address") return Json(iptv_address(S(a.at(0))));
    if (fn == "ref_key") return Json(ref_key(S(a.at(0))));
    if (fn == "picon_name") return Json(picon_name(S(a.at(0))));
    if (fn == "e2_length") return Json(static_cast<int64_t>(e2_length(a.at(0).is_null() ? "" : S(a.at(0)))));
    if (fn == "e2_int") return Json(static_cast<int64_t>(e2_int(a.at(0))));
    if (fn == "tvh_num") return Json(static_cast<int64_t>(tvh_num(a.at(0))));
    if (fn == "e2_stream_url") return Json(e2_stream_url(addr(a.at(0), a.at(1), a.at(2), a.at(3), 80), S(a.at(4))));
    if (fn == "e2_icon") return Json(e2_icon(addr(a.at(0), a.at(1), a.at(2), a.at(3), 80), a.at(4).truthy(), S(a.at(5))));
    if (fn == "e2_channel_rows") {
        BoxAddress b = addr(a.at(0), a.at(1), a.at(2), a.at(3), 80);
        Json tree = a.at(7); std::vector<Json> out;
        auto services = [&](const std::string& sref) -> E2Items { Json v = tree.get(sref); if (v.is_string()) throw std::runtime_error("x"); return items_of(v); };
        e2_channel_rows(b, a.at(4).truthy(), items_of(a.at(5)), S(a.at(6)), 1, out, "", services);
        return arr(out);
    }
    if (fn == "e2_recording") return e2_recording(addr(a.at(0), a.at(1), a.at(2), a.at(3), 80), a.at(4));
    if (fn == "tvh_rows") return arr(tvh_rows(addr(a.at(0), a.at(1), a.at(2), a.at(3), 80), vec(a.at(4)), vec(a.at(5)), "box_all_channels"));
    if (fn == "tvh_recordings") return arr(tvh_recordings(addr(a.at(0), a.at(1), a.at(2), Json::object(), 80), vec(a.at(3))));
    if (fn == "hdhr_major") return Json(static_cast<int64_t>(hdhr_major(S(a.at(0)))));
    if (fn == "hdhr_rows") return arr(hdhr_rows(addr(a.at(0), a.at(1), a.at(2), a.at(3), 80), a.at(4), "box_channels", "box_favorites"));
    if (fn == "hdhr_packet") { Json o = Json::array(); for (unsigned char c : hdhr_discover_packet()) o.push(Json(static_cast<int64_t>(c))); return o; }
    if (fn == "hdhr_reply") { std::string d; for (auto& x : vec(a.at(0))) d += static_cast<char>(x.integer()); return hdhr_parse_reply(d, S(a.at(1))); }
    (void)bools;
    throw std::runtime_error("no such case: " + fn);
}

int main(int, char** argv) {
    std::ifstream f(argv[1]); std::stringstream ss; ss << f.rdbuf();
    Json cases = *Json::parse(ss.str());
    std::string out = "[";
    for (size_t i = 0; i < cases.size(); i++) {
        if (i) out += ",";
        Json r = Json::object();
        try { r.set("ok", run(cases.at(i).get_string("fn"), cases.at(i).get("args"))); }
        catch (const std::exception& e) { r.set("err", std::string("ERR")); (void)e; }
        out += r.dump();
    }
    std::puts((out + "]").c_str());
}
