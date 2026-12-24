// Runs the cases of make_nerd_cases.py through the C++ Nerd logic and prints {"ok": ...} / {"err": ...} per case.
#include <fstream>
#include <sstream>
#include "../core/nerd_logic.h"
using namespace arm;

static Json arr(const std::vector<Json>& v) { Json a = Json::array(); for (auto& x : v) a.push(x); return a; }
static std::vector<Json> vec(const Json& a) { return a.is_array() ? a.items() : std::vector<Json>{}; }
static std::string S(const Json& j) { return j.is_string() ? j.str() : ""; }
static Json strs(const std::vector<std::string>& v) { Json a = Json::array(); for (auto& x : v) a.push(Json(x)); return a; }
static Json pairs(const OptionPairs& p) { Json a = Json::array(); for (auto& kv : p) a.push(strs({kv.first, kv.second})); return a; }
static Json cap_json(const Cap& c) { Json o = Json::object(); o.set("height", static_cast<int64_t>(c.height)); o.set("bits", static_cast<int64_t>(c.bits)); o.set("lowest", c.lowest); return o; }
static Cap cap_from(const Json& d) { Cap c; c.height = d.has("height") ? d.get("height").integer() : 0; c.bits = d.has("bits") ? d.get("bits").integer() : 0; c.lowest = d.get("lowest").truthy(); return c; }
static void load(MemorySettings& m, const Json& d) { for (auto& kv : d.members()) m.set(kv.first, py_str(kv.second)); }
static Json dump(const MemorySettings& m) { Json o = Json::object(); for (auto& kv : m.m_) o.set(kv.first, kv.second); return o; }
static Json optj(const std::optional<long long>& v) { return v ? Json(static_cast<int64_t>(*v)) : Json(); }
static Json numjson(const NumMap& n) { Json o = Json::object(); for (auto& p : n.v) o.set(p.first, static_cast<int64_t>(p.second)); return o; }
static Json optstr(const std::optional<std::string>& s) { return s ? Json(*s) : Json(); }

static Json run(const std::string& fn, const Json& a) {
    if (fn == "cap_of") return cap_json(cap_of(a.at(0), a.at(1)));
    if (fn == "hls_options") return pairs(hls_mpv_options(cap_from(a.at(0)), a.at(1).truthy()));
    if (fn == "describe") return Json(describe(cap_from(a.at(0))));
    if (fn == "pick") return hls_pick(a.at(0), cap_from(a.at(1)));
    if (fn == "chno_valid") return optj(chno_valid(a.at(0)));
    if (fn == "chno_seq") {
        MemorySettings st; Json res = Json::array();
        for (const auto& op : vec(a.at(0))) {
            std::string kind = S(op.at(0)), pid = S(op.at(1));
            if (kind == "raw") { st.set(chno_key(pid), S(op.at(2))); chno_applied().erase(pid); res.push(Json()); }
            else if (kind == "set") res.push(optstr(chno_set(st, pid, op.at(2), op.at(3))));
            else if (kind == "clear_all") res.push(Json(static_cast<int64_t>(chno_clear_all(st, pid))));
            else if (kind == "number_all") res.push(numjson(chno_number_all(st, pid, vec(op.at(2)), op.at(3).truthy())));
            else if (kind == "find") { auto rows = vec(op.at(2)); auto f = chno_find(rows, op.at(3), chno_stored(&st, pid)); res.push(f ? Json(static_cast<int64_t>(*f)) : Json()); }
            else {
                NumMap nums = chno_stored(&st, pid); auto rows = vec(op.at(2));
                Json sh = Json::array(); for (auto& r : rows) sh.push(chno_shown(r, nums));
                chno_apply(rows, pid, nums);
                Json o = Json::object(); o.set("shown", sh); o.set("applied", arr(rows)); res.push(o);
            }
            res.push(dump(st));
        }
        return res;
    }
    if (fn == "parse_mpv_options") return pairs(parse_mpv_options(S(a.at(0))));
    if (fn == "parse_headers") return parse_headers(S(a.at(0)));
    if (fn == "parse_ifconfig") return strs(parse_ifconfig(S(a.at(0))));
    if (fn == "parse_ipconfig") return strs(parse_ipconfig(S(a.at(0))));
    if (fn == "is_home_host") return Json(is_home_host(S(a.at(0))));
    if (fn == "is_own_file") return Json(is_own_file(S(a.at(0))));
    if (fn == "is_lan_url") return Json(is_lan_url(S(a.at(0))));
    if (fn == "is_local_stream") return Json(is_local_stream(S(a.at(0)), S(a.at(1))));
    if (fn == "is_loopback") return Json(is_loopback_url(S(a.at(0))));
    if (fn == "profile" || fn == "core_options" || fn == "vpn") {
        MemorySettings m; load(m, a.at(0)); Nerd n; n.s = &m;
        if (fn == "core_options") return pairs(n.core_options(a.at(1).truthy()));
        if (fn == "vpn") return Json(n.vpn_blocks(a.at(1).truthy()));
        Json o = Json::object(), src = a.at(1);
        o.set("ua", n.user_agent(src)); o.set("headers", n.headers(src)); o.set("proxy", n.proxy(src, S(a.at(2)))); o.set("stream", n.stream_options(src, S(a.at(2)))); o.set("cap", cap_json(n.hls_cap()));
        return o;
    }
    if (fn == "blocks_stream") { MemorySettings m; load(m, a.at(0)); Nerd n; n.s = &m; return Json(n.blocks_stream(S(a.at(1)), S(a.at(2)))); }
    if (fn == "vpn_interfaces") { std::vector<std::string> names; for (auto& x : vec(a.at(0))) names.push_back(S(x)); return strs(vpn_interfaces(&names)); }
    if (fn == "snp_name") return Json(snp_name(S(a.at(0))));
    if (fn == "picon_names") return strs(picon_names(a.at(0)));
    if (fn == "picon_index") { Json o = Json::object(); for (auto& kv : picon_index(S(a.at(0)))) o.set(kv.first, kv.second); return o; }
    if (fn == "decorate") {
        MemorySettings m; load(m, a.at(0)); Nerd n; n.s = &m; chno_applied().clear();
        auto rows = vec(a.at(2)); decorate(rows, n, S(a.at(1)));
        return arr(rows);
    }
    if (fn == "udpxy") { MemorySettings m; load(m, a.at(0)); Nerd n; n.s = &m; return Json(udpxy_url(S(a.at(1)), n, a.at(2))); }
    if (fn == "set_epg_map") {
        Json res = Json::array();
        for (const auto& init : vec(a.at(1))) { MemorySettings m; load(m, init); set_epg_map(m, S(a.at(0)), a.at(2), a.at(3).is_null() ? "" : S(a.at(3))); res.push(dump(m)); }
        return res;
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
