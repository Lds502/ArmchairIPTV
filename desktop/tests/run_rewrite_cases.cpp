// Runs the cases of make_rewrite_cases.py through the C++ rewrite logic and prints {"ok": ...} / {"err": ...} per case.
#include <fstream>
#include <sstream>
#include "../core/url_rewrite_logic.h"
using namespace arm;

static std::vector<rw::Rule> rules_of(const Json& a) {
    std::vector<rw::Rule> r;
    for (const auto& x : a.items()) r.push_back(rw::Rule{x.get("find").str(), x.get("replace").str(), x.get("regex").truthy()});
    return r;
}
static Json run(const std::string& fn, const Json& a) {
    if (fn == "verdict") return Json(rw::engine().verdict(a.at(0).str(), a.at(1).str(), a.at(2).truthy()));
    if (fn == "apply") {
        auto rs = rules_of(a.at(1));
        for (auto& r : rs) if (rw::problem(r).rfind("too slow", 0) == 0) { Json o = Json::object(); o.set("skip", true); return o; }
        return Json(rw::apply(a.at(0).str(), rs));
    }
    if (fn == "parse") {
        Json out = Json::array();
        for (auto& r : rw::parse(a.at(0))) { Json t = Json::array(); t.push(Json(r.find)); t.push(Json(r.replace)); t.push(Json(r.regex)); out.push(t); }
        return out;
    }
    if (fn == "dump") return Json(rw::dump(rules_of(a.at(0))));
    throw std::runtime_error("unknown fn " + fn);
}
int main(int, char** argv) {
    std::ifstream f(argv[1]);
    std::stringstream ss; ss << f.rdbuf();
    auto cases = Json::parse(ss.str());
    Json out = Json::array();
    for (const auto& c : cases->items()) {
        Json o = Json::object();
        try { o.set("ok", run(c.get("fn").str(), c.get("args"))); }
        catch (const std::exception& e) { o.set("err", std::string(e.what())); }
        out.push(o);
    }
    std::puts(out.dump(true, false).c_str());
}
