// Runs the scenarios of make_model_cases.py through the C++ channel rows (core/channel_model.h).
#include <fstream>
#include <sstream>
#include "../core/channel_model.h"
using namespace arm;

static const char* ROLE_NAMES[] = {"NAME", "NUM", "ICON", "NOW", "NEXT", "FAV", "BLOCKS"};
static ChannelRows::Role role_of(const std::string& n) {
    for (int i = 0; i < 7; i++) if (n == ROLE_NAMES[i]) return static_cast<ChannelRows::Role>(i);
    return ChannelRows::NAME;
}
static std::string fmt(double v) { char b[40]; std::snprintf(b, sizeof b, "%.15g", v); return b; }
// Python prints a float as 1790000000.0 and an int as 1790000000: the logs only carry ints here
int main(int, char** argv) {
    std::ifstream f(argv[1]); std::stringstream ss; ss << f.rdbuf();
    auto parsed = Json::parse(ss.str());
    if (!parsed) { std::fprintf(stderr, "bad cases\n"); return 2; }
    const Json top = *parsed;
    Json out = Json::array();
    for (const auto& c : top.items()) {
        std::vector<std::string> log;
        double clk = c.get("now").number();
        std::vector<std::function<void()>> armed;
        ChannelRows m;
        m.clock = [&] { return clk; };
        m.changed = [&](int a, int b, unsigned roles) {
            std::string s = "changed:" + std::to_string(a) + "-" + std::to_string(b) + ":";
            bool first = true;
            for (auto [bit, name] : {std::pair<unsigned, const char*>{ChannelRows::R_NOW, "NOW"}, {ChannelRows::R_NEXT, "NEXT"}, {ChannelRows::R_BLOCKS, "BLOCKS"}, {ChannelRows::R_FAV, "FAV"}})
                if (roles & bit) { if (!first) s += ","; s += name; first = false; }
            log.push_back(s);
        };
        m.begin_reset = [&] { log.push_back("begin_reset"); };
        m.end_reset = [&] { log.push_back("end_reset"); };
        m.want_epg = [&](const Json& sid) { log.push_back("want_epg:" + sid.dump()); };
        m.want_week = [&](const Json& sid) { log.push_back("want_week:" + sid.dump()); };
        m.arm_flush = [&](int ms) { log.push_back("arm:" + std::to_string(ms)); armed.push_back([&m] { m.flush(); }); };
        auto keys = [](const Json& arr) { std::set<std::string> s; const Json a = arr; for (const auto& x : a.items()) s.insert(ChannelRows::key(x)); return s; };
        auto rows_of = [](const Json& arr) { std::vector<Json> v; const Json a = arr; for (const auto& x : a.items()) v.push_back(x); return v; };
        m.set_rows(rows_of(c.get("rows")), keys(c.get("favs")));
        Json res = Json::array();
        const Json ops = c.get("ops");
        for (const auto& op : ops.items()) {
            std::string k = op.at(0).str();
            Json r = Json::object(), v;
            if (k == "set_rows") m.set_rows(rows_of(op.at(1)), keys(op.at(2)));
            else if (k == "set_epg") m.set_epg(op.at(1), op.at(2));
            else if (k == "set_week") m.set_week(op.at(1), rows_of(op.at(2)));
            else if (k == "set_day") { m.set_day(static_cast<int>(op.at(1).number())); v = Json(m.day); }
            else if (k == "set_fav") m.set_fav(op.at(1), op.at(2).truthy());
            else if (k == "clear_epg") m.clear_epg();
            else if (k == "data") v = m.data(static_cast<int>(op.at(1).number()), role_of(op.at(2).str()));
            else if (k == "blocks") { v = Json::array(); for (auto& b : m.blocks(static_cast<int>(op.at(1).number()))) v.push(b); }
            else if (k == "advance") clk += op.at(1).number();
            else if (k == "batch") m.batch_ms = static_cast<int>(op.at(1).number());
            else if (k == "flush") { auto fs = armed; armed.clear(); for (auto& fn : fs) fn(); v = Json(static_cast<int>(fs.size())); }
            else if (k == "window") { auto w = m.window(); v = Json::array(); v.push(Json(w.first)); v.push(Json(w.second)); }
            else if (k == "archive_days") v = Json(m.archive_days_of(op.at(1)));
            else if (k == "day_start") v = Json(m.day_start(static_cast<int>(op.at(1).number())));
            r.set("ok", v);
            res.push(r);
        }
        Json e = Json::object(); e.set("res", res);
        Json lg = Json::array(); for (auto& s : log) lg.push(Json(s));
        e.set("log", lg);
        out.push(e);
    }
    std::puts(out.dump(true).c_str());
    (void)fmt;
    return 0;
}
