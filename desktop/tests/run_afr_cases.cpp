#include <fstream>
#include <sstream>
#include <iostream>
#include "../core/afr.h"
using namespace arm; using namespace arm::afr;
static Json norm(const Outputs& outs, bool xy = false) {
    Json a = Json::array();
    for (const auto& o : outs) {
        Json j = Json::object(); j.set("name", Json(o.name)); j.set("mode", Json(o.mode)); j.set("w", Json(o.w)); j.set("h", Json(o.h)); j.set("hz", Json(o.hz));
        Json ms = Json::array(); for (const auto& m : o.modes) { Json r = Json::array(); r.push(Json(m.id)); r.push(Json(m.w)); r.push(Json(m.h)); r.push(Json(m.hz)); ms.push(r); }
        j.set("modes", ms);
        if (xy) { j.set("x", Json(o.x)); j.set("y", Json(o.y)); j.set("scale", Json(o.scale)); }
        a.push(j);
    }
    return a;
}
int main(int, char** argv) {
    std::ifstream f(argv[1]); std::stringstream ss; ss << f.rdbuf();
    auto cases = Json::parse(ss.str()); Json out = Json::array();
    const Json cs = *cases;
    for (const auto& c : cs.items()) {
        std::string t = c.get("t").str(), text = c.get("text").is_string() ? c.get("text").str() : "";
        Json r;
        if (t == "kscreen") r = norm(parse_outputs(text));
        else if (t == "pick") { auto o = parse_outputs(text); std::string m = o.empty() ? "" : pick_mode(o[0], c.get("fps").number()); r = m.empty() ? Json() : Json(m); }
        else if (t == "xrandr") r = norm(parse_xrandr(text));
        else if (t == "wlr") r = norm(parse_wlr_randr(text));
        else if (t == "hypr") r = norm(parse_hyprland(text), true);
        else if (t == "mutter") { auto st = parse_mutter(text); Json o = Json::object(); o.set("p", st ? norm(st->outputs) : Json()); o.set("serial", st ? Json(static_cast<int64_t>(st->serial)) : Json()); r = o; }
        else if (t == "mutterset") {
            Json calls = Json::array();
            Mutter m; m.run = [&](const std::vector<std::string>& cmd, int) -> RunResult { Json a = Json::array(); for (auto& x : cmd) a.push(Json(x)); calls.push(a); return {0, cmd.back().find("GetCurrentState") != std::string::npos ? text : ""}; };
            bool ok = m.set(c.get("name").str(), c.get("mode").str());
            Json o = Json::object(); o.set("ok", Json(ok)); o.set("calls", calls); r = o;
        }
        else if (t == "frame") {
            std::string kind = c.get("kind").str();
            std::map<std::string, std::string> env = kind == "kscreen" ? std::map<std::string, std::string>{{"XDG_CURRENT_DESKTOP", "KDE"}, {"XDG_SESSION_TYPE", "wayland"}}
                : kind == "xrandr" ? std::map<std::string, std::string>{{"XDG_CURRENT_DESKTOP", "XFCE"}, {"XDG_SESSION_TYPE", "x11"}} : std::map<std::string, std::string>{{"XDG_CURRENT_DESKTOP", "sway"}, {"XDG_SESSION_TYPE", "wayland"}};
            std::vector<int> rcs; { const Json a = c.get("rcs"); for (const auto& x : a.items()) rcs.push_back(static_cast<int>(x.integer())); }
            Json calls = Json::array(), saved = Json::array();
            Run run = [&](const std::vector<std::string>& cmd, int) -> RunResult {
                Json a = Json::array(); for (auto& s : cmd) a.push(Json(s)); calls.push(a);
                if (cmd[0] == "kscreen-doctor" && cmd[1] == "-j") return {0, text};
                if (cmd[0] == "xrandr" && cmd[1] == "--query") return {0, text};
                if (cmd[0] == "wlr-randr" && cmd.size() == 1) return {0, text};
                int rc = 0; if (!rcs.empty()) { rc = rcs.front(); rcs.erase(rcs.begin()); }
                return {rc, ""};
            };
            FrameRate fr(env, [](const std::string&) { return true; }, run, [&](const std::string& v) { saved.push(Json(v)); });
            Json msgs = Json::array(); { const Json a = c.get("fps"); for (const auto& x : a.items()) msgs.push(Json(fr.apply(x.number()))); } msgs.push(Json(fr.restore()));
            Json o = Json::object(); o.set("msgs", msgs); o.set("calls", calls); o.set("saved", saved);
            if (fr.undo) { Json u = Json::array(); u.push(Json(fr.undo->first)); u.push(Json(fr.undo->second)); o.set("undo", u); } else o.set("undo", Json());
            r = o;
        }
        else if (t == "choose") {
            std::map<std::string, std::string> env; { const Json e = c.get("env"); for (const auto& kv : e.members()) env[kv.first] = kv.second.str(); }
            bool have = c.get("have").truthy();
            FrameRate fr(env, [have](const std::string&) { return have; }, nullptr);
            Json o = Json::object(); o.set("label", Json(fr.label())); o.set("reason", Json(fr.reason)); o.set("ok", Json(fr.available())); r = o;
        }
        out.push(r);
    }
    std::cout << out.dump(true);
}
