// Match the screen's refresh rate to the video (afr.py): the parsers for each desktop's tool, the choice of mode, and switching
// and restoring. Qt-free: the commands are run through a function the caller gives, so the tests can answer for them.
#pragma once
#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <regex>
#include <string>
#include <utility>
#include <vector>
#include "json_value.h"

namespace arm {
namespace afr {

constexpr double TOLERANCE = 0.12;  // Hz: 23.976 and 24 are the same thing here
constexpr double SMOOTH_HZ = 47.5;  // the interface redraws this often or more: a bar being scrubbed looks choppy at 24 Hz
inline const int MULTIPLES[5] = {1, 2, 3, 4, 5};

struct Mode {
    std::string id;
    int w = 0, h = 0;
    double hz = 0;
};
struct Output {
    std::string name, mode;
    int w = 0, h = 0;
    double hz = 0;
    std::vector<Mode> modes;
    int priority = 99;
    int x = 0, y = 0;
    double scale = 1;
};
using Outputs = std::vector<Output>;

inline double to_d(const std::string& s) {
    return std::strtod(s.c_str(), nullptr);
}

inline Outputs parse_outputs(const std::string& text) {  // `kscreen-doctor -j`
    Outputs outs;
    auto data = Json::parse(text);
    if (!data || !data->is_object()) return outs;
    const Json list = data->get("outputs");
    if (!list.is_array()) return outs;
    for (const auto& o : list.items()) {
        if (!o.is_object() || !o.get("enabled").truthy()) continue;
        if (o.find("connected") && !o.get("connected").truthy()) continue;
        std::vector<Mode> modes;
        const Json ms = o.get("modes");
        if (ms.is_array())
            for (const auto& m : ms.items()) {
                if (!m.is_object() || !m.find("id") || !m.find("refreshRate")) continue;
                const Json size = m.get("size");
                if (!size.is_object() || !size.find("width") || !size.find("height")) continue;
                if (!size.get("width").is_number() || !size.get("height").is_number() || !m.get("refreshRate").is_number())
                    continue;
                Mode k;
                k.id = m.get("id").is_string() ? m.get("id").str() : m.get("id").dump();
                k.w = static_cast<int>(size.get("width").integer());
                k.h = static_cast<int>(size.get("height").integer());
                k.hz = m.get("refreshRate").number();
                modes.push_back(k);
            }
        std::string cur_id = o.get("currentModeId").is_string() ? o.get("currentModeId").str() : o.get("currentModeId").dump();
        const Mode* cur = nullptr;
        for (const auto& m : modes)
            if (m.id == cur_id) {
                cur = &m;
                break;
            }
        if (!cur || !o.get("name").truthy()) continue;
        Output out;
        out.name = o.get("name").str();
        out.mode = cur->id;
        out.w = cur->w;
        out.h = cur->h;
        out.hz = cur->hz;
        out.modes = modes;
        out.priority =
            o.find("priority") ? (o.get("priority").is_int() ? static_cast<int>(o.get("priority").integer()) : 99) : 99;
        outs.push_back(out);
    }
    std::stable_sort(outs.begin(), outs.end(), [](const Output& a, const Output& b) { return a.priority < b.priority; });
    return outs;
}

// The mode id for `fps` video: the closest to a whole multiple of the frame rate, at the current size ("" when nothing fits:
// leave the screen alone).
inline std::string pick_mode(const Output& out, double fps) {
    if (fps < 10 || fps > 130) return "";
    std::vector<const Mode*> same;
    for (const auto& m : out.modes)
        if (m.w == out.w && m.h == out.h) same.push_back(&m);
    std::vector<int> ks;
    for (int k : MULTIPLES)
        if (fps * k >= SMOOTH_HZ) ks.push_back(k);
    std::vector<int> low;
    for (int k : MULTIPLES)
        if (fps * k < SMOOTH_HZ) low.push_back(k);
    std::reverse(low.begin(), low.end());
    ks.insert(ks.end(), low.begin(), low.end());
    for (int k : ks) {
        double want = fps * k;
        const Mode* best = nullptr;
        for (const Mode* m : same)
            if (std::fabs(m->hz - want) <= TOLERANCE * std::max(1, k) &&
                (!best || std::fabs(m->hz - want) < std::fabs(best->hz - want)))
                best = m;
        if (best) return best->id;
    }
    return "";
}

inline std::vector<std::string> split_lines(const std::string& t) {
    std::vector<std::string> v;
    size_t a = 0;
    while (a <= t.size()) {
        size_t b = t.find('\n', a);
        if (b == std::string::npos) {
            if (a < t.size()) v.push_back(t.substr(a));
            break;
        }
        v.push_back(t.substr(a, b - a));
        a = b + 1;
    }
    for (auto& l : v)
        if (!l.empty() && l.back() == '\r') l.pop_back();
    return v;
}
inline bool is_space(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

inline Outputs parse_xrandr(const std::string& text) {
    static const std::regex head(R"(^(\S+) (connected|disconnected)\b(.*)$)"), geom(R"(\d+x\d+\+-?\d+\+-?\d+)"),
        modeline(R"(^\s+(\d+)x(\d+)(i?)\s+(.*)$)"), tok(R"((\d+(?:\.\d+)?)([*+]*))");
    Outputs outs;
    int cur = -1;
    for (const auto& line : split_lines(text)) {
        std::smatch m;
        if (std::regex_match(line, m, head)) {
            cur = -1;
            std::string rest = m[3].str();
            if (m[2].str() != "connected" || !std::regex_search(rest, geom)) continue;
            Output o;
            o.name = m[1].str();
            o.priority = rest.find(" primary") != std::string::npos ? 0 : 1;
            outs.push_back(o);
            cur = static_cast<int>(outs.size()) - 1;
            continue;
        }
        if (!std::regex_match(line, m, modeline) || cur < 0 || !m[3].str().empty()) continue;  // interlaced modes are left out
        int w = std::stoi(m[1].str()), h = std::stoi(m[2].str());
        std::string rates = m[4].str();
        for (auto it = std::sregex_iterator(rates.begin(), rates.end(), tok); it != std::sregex_iterator(); ++it) {
            Mode mode;
            mode.id = std::to_string(w) + "x" + std::to_string(h) + "@" + (*it)[1].str();
            mode.w = w;
            mode.h = h;
            mode.hz = to_d((*it)[1].str());
            Output& o = outs[cur];
            o.modes.push_back(mode);
            if ((*it)[2].str().find('*') != std::string::npos) {
                o.mode = mode.id;
                o.w = w;
                o.h = h;
                o.hz = mode.hz;
            }
        }
    }
    Outputs keep;
    for (auto& o : outs)
        if (!o.mode.empty()) keep.push_back(o);
    std::stable_sort(keep.begin(), keep.end(), [](const Output& a, const Output& b) { return a.priority < b.priority; });
    return keep;
}

inline Outputs parse_wlr_randr(const std::string& text) {
    static const std::regex name_re(R"(^(\S+)\s)"), en_re(R"(^\s+Enabled:\s*no)"),
        mode_re(R"(^\s+(\d+)x(\d+) px,\s*([\d.]+) Hz(?:\s*\((.*?)\))?)");
    Outputs outs;
    std::vector<bool> on;
    int cur = -1;
    for (const auto& line : split_lines(text)) {
        std::smatch m;
        if (!line.empty() && !is_space(line[0])) {
            std::string l2 = line + " ";
            if (std::regex_search(l2, m, name_re)) {
                Output o;
                o.name = m[1].str();
                o.priority = static_cast<int>(outs.size());
                outs.push_back(o);
                on.push_back(true);
                cur = static_cast<int>(outs.size()) - 1;
                continue;
            }
        }
        if (cur < 0) continue;
        if (std::regex_search(line, en_re)) on[cur] = false;
        if (std::regex_search(line, m, mode_re)) {
            int w = std::stoi(m[1].str()), h = std::stoi(m[2].str());
            Mode mode;
            mode.id = std::to_string(w) + "x" + std::to_string(h) + "@" + m[3].str();
            mode.w = w;
            mode.h = h;
            mode.hz = to_d(m[3].str());
            Output& o = outs[cur];
            o.modes.push_back(mode);
            if (m[4].str().find("current") != std::string::npos) {
                o.mode = mode.id;
                o.w = w;
                o.h = h;
                o.hz = mode.hz;
            }
        }
    }
    Outputs keep;
    for (size_t i = 0; i < outs.size(); i++)
        if (on[i] && !outs[i].mode.empty()) keep.push_back(outs[i]);
    return keep;
}

inline Outputs parse_hyprland(const std::string& text) {
    static const std::regex mode_re(R"(^(\d+)x(\d+)@([\d.]+)Hz$)");
    Outputs outs;
    auto data = Json::parse(text);
    if (!data || !data->is_array()) return outs;
    int i = 0;
    for (const auto& o : data->items()) {
        int idx = i++;
        if (!o.is_object() || o.get("disabled").truthy()) continue;
        if (!o.find("width") || !o.find("height") || !o.find("refreshRate") || !o.find("name")) continue;
        if (!o.get("width").is_number() || !o.get("height").is_number() || !o.get("refreshRate").is_number()) continue;
        int w = static_cast<int>(o.get("width").integer()), h = static_cast<int>(o.get("height").integer());
        double hz = o.get("refreshRate").number();
        std::vector<Mode> modes;
        const Json am = o.get("availableModes");
        if (am.is_array())
            for (const auto& s : am.items()) {
                std::string str = s.is_string() ? s.str() : s.dump();
                std::smatch m;
                if (std::regex_match(str, m, mode_re)) {
                    Mode k;
                    k.id = m[1].str() + "x" + m[2].str() + "@" + m[3].str();
                    k.w = std::stoi(m[1].str());
                    k.h = std::stoi(m[2].str());
                    k.hz = to_d(m[3].str());
                    modes.push_back(k);
                }
            }
        const Mode* cur = nullptr;
        for (const auto& m : modes)
            if (m.w == w && m.h == h && (!cur || std::fabs(m.hz - hz) < std::fabs(cur->hz - hz))) cur = &m;
        if (!cur || std::fabs(cur->hz - hz) > 0.5) continue;
        Output out;
        out.name = o.get("name").str();
        out.mode = cur->id;
        out.w = w;
        out.h = h;
        out.hz = cur->hz;
        out.modes = modes;
        out.priority = idx;
        out.x = o.find("x") ? static_cast<int>(o.get("x").integer()) : 0;
        out.y = o.find("y") ? static_cast<int>(o.get("y").integer()) : 0;
        out.scale = o.find("scale") ? o.get("scale").number() : 1.0;
        outs.push_back(out);
    }
    return outs;
}

// ---- GNOME: gdbus prints GVariant text ----
struct GVariantReader {
    const std::string& s;
    size_t i = 0;
    explicit GVariantReader(const std::string& t) : s(t) {}
    void ws() {
        while (i < s.size() && is_space(s[i])) i++;
    }
    bool word(const char* w) {
        size_t n = std::char_traits<char>::length(w);
        if (s.compare(i, n, w) == 0 &&
            (i + n >= s.size() || !(std::isalnum(static_cast<unsigned char>(s[i + n])) || s[i + n] == '_'))) {
            i += n;
            return true;
        }
        return false;
    }
    Json value() {
        ws();
        if (i >= s.size()) throw std::runtime_error("end");
        char c = s[i];
        if (c == '@') {
            while (i < s.size() && !is_space(s[i])) i++;
            return value();
        }  // a type note: @a{sv}
        if (c == '<') {
            i++;
            Json v = value();
            ws();
            expect('>');
            return v;
        }  // a variant
        if (c == '\'' || c == '"') return string(c);
        if (c == '(') {
            i++;
            return list(')');
        }
        if (c == '[') {
            i++;
            return list(']');
        }
        if (c == '{') {
            i++;
            Json o = Json::object();
            ws();
            while (i < s.size() && s[i] != '}') {
                Json k = value();
                ws();
                expect(':');
                Json v = value();
                o.set(k.is_string() ? k.str() : k.dump(), v);
                ws();
                if (i < s.size() && s[i] == ',') i++;
                ws();
            }
            expect('}');
            return o;
        }
        if (word("true")) return Json(true);
        if (word("false")) return Json(false);
        for (const char* t : {"uint16", "uint32", "uint64", "int16", "int32", "int64", "byte", "double", "handle"})
            if (word(t)) {
                ws();
                return value();
            }
        return number();
    }
    void expect(char c) {
        if (i >= s.size() || s[i] != c) throw std::runtime_error("bad variant text");
        i++;
    }
    Json list(char close) {
        Json a = Json::array();
        ws();
        while (i < s.size() && s[i] != close) {
            a.push(value());
            ws();
            if (i < s.size() && s[i] == ',') i++;
            ws();
        }
        expect(close);
        return a;
    }
    Json string(char q) {
        i++;
        std::string out;
        while (i < s.size() && s[i] != q) {
            if (s[i] == '\\' && i + 1 < s.size()) {
                i++;
                char e = s[i];
                out += e == 'n' ? '\n' : e == 't' ? '\t' : e;
                i++;
            } else
                out += s[i++];
        }
        expect(q);
        return Json(out);
    }
    Json number() {
        size_t a = i;
        while (i < s.size() && (std::isalnum(static_cast<unsigned char>(s[i])) || s[i] == '.' || s[i] == '-' || s[i] == '+')) i++;
        std::string t = s.substr(a, i - a);
        if (t.empty()) throw std::runtime_error("bad variant text");
        if (t.find_first_of(".eE") != std::string::npos && t.compare(0, 2, "0x") != 0) {
            char* e = nullptr;
            double d = std::strtod(t.c_str(), &e);
            if (*e) throw std::runtime_error("bad number");
            return Json(d);
        }
        char* e = nullptr;
        long long v = std::strtoll(t.c_str(), &e, 0);
        if (*e) throw std::runtime_error("bad number");
        return Json(static_cast<int64_t>(v));
    }
};

struct Logical {
    int x = 0, y = 0;
    double scale = 1;
    int transform = 0;
    bool primary = false;
    std::vector<std::string> monitors;
};
struct MutterState {
    long long serial = 0;
    Outputs outputs;
    std::vector<Logical> logical;
    std::map<std::string, std::string> current;
};

inline std::optional<MutterState> parse_mutter(const std::string& text) {
    try {
        GVariantReader r(text);
        Json root = r.value();
        if (!root.is_array() || root.size() != 4) return std::nullopt;
        MutterState st;
        st.serial = root.at(0).integer();
        std::map<std::string, std::vector<Mode>> modes_of;
        for (const auto& mon : root.at(1).items()) {
            std::string name = mon.at(0).at(0).str();
            std::vector<Mode> ms;
            for (const auto& m : mon.at(1).items()) {
                Mode k;
                k.id = m.at(0).str();
                k.w = static_cast<int>(m.at(1).integer());
                k.h = static_cast<int>(m.at(2).integer());
                k.hz = m.at(3).number();
                ms.push_back(k);
                if (m.at(6).get("is-current").truthy()) st.current[name] = k.id;
            }
            modes_of[name] = ms;
        }
        for (const auto& lm : root.at(2).items()) {
            Logical l;
            l.x = static_cast<int>(lm.at(0).integer());
            l.y = static_cast<int>(lm.at(1).integer());
            l.scale = lm.at(2).number();
            l.transform = static_cast<int>(lm.at(3).integer());
            l.primary = lm.at(4).truthy();
            for (const auto& m : lm.at(5).items()) l.monitors.push_back(m.at(0).str());
            st.logical.push_back(l);
            for (const auto& name : l.monitors) {
                const Mode* cur = nullptr;
                auto it = st.current.find(name);
                if (it != st.current.end())
                    for (const auto& q : modes_of[name])
                        if (q.id == it->second) {
                            cur = &q;
                            break;
                        }
                if (cur) {
                    Output o;
                    o.name = name;
                    o.mode = cur->id;
                    o.w = cur->w;
                    o.h = cur->h;
                    o.hz = cur->hz;
                    o.modes = modes_of[name];
                    o.priority = l.primary ? 0 : 1;
                    st.outputs.push_back(o);
                }
            }
        }
        std::stable_sort(st.outputs.begin(), st.outputs.end(),
                         [](const Output& a, const Output& b) { return a.priority < b.priority; });
        return st;
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

// ---- choosing and driving a backend ----
struct RunResult {
    int rc = 1;
    std::string out;
};
using Run = std::function<RunResult(const std::vector<std::string>& cmd, int timeout)>;
using Which = std::function<bool(const std::string& tool)>;

struct Backend {
    std::string label, tool;
    Run run;
    virtual ~Backend() = default;
    RunResult exec(const std::vector<std::string>& cmd, int timeout = 8) const {
        try {
            return run(cmd, timeout);
        } catch (...) {
            return {1, ""};
        }
    }
    virtual Outputs outputs() const { return {}; }
    virtual bool set(const std::string&, const std::string&) const { return false; }
};
struct KScreen : Backend {
    KScreen() {
        label = "KDE Plasma";
        tool = "kscreen-doctor";
    }
    Outputs outputs() const override { return parse_outputs(exec({"kscreen-doctor", "-j"}, 6).out); }
    bool set(const std::string& name, const std::string& mode) const override {
        return exec({"kscreen-doctor", "output." + name + ".mode." + mode}, 10).rc == 0;
    }
};
struct XRandR : Backend {
    XRandR() {
        label = "X11";
        tool = "xrandr";
    }
    Outputs outputs() const override { return parse_xrandr(exec({"xrandr", "--query"}, 6).out); }
    bool set(const std::string& name, const std::string& mode) const override {
        size_t at = mode.find('@');
        std::string size = mode.substr(0, at), rate = at == std::string::npos ? "" : mode.substr(at + 1);
        return exec({"xrandr", "--output", name, "--mode", size, "--rate", rate}, 10).rc == 0;
    }
};
struct WlrRandR : Backend {
    WlrRandR() {
        label = "this Wayland compositor";
        tool = "wlr-randr";
    }
    Outputs outputs() const override { return parse_wlr_randr(exec({"wlr-randr"}, 6).out); }
    bool set(const std::string& name, const std::string& mode) const override {
        return exec({"wlr-randr", "--output", name, "--mode", mode + "Hz"}, 10).rc == 0;
    }
};
inline std::string fmt_g(double v) {
    char b[32];
    std::snprintf(b, sizeof b, "%g", v);
    return b;
}
struct Hyprland : Backend {
    Hyprland() {
        label = "Hyprland";
        tool = "hyprctl";
    }
    Outputs outputs() const override { return parse_hyprland(exec({"hyprctl", "monitors", "-j"}, 6).out); }
    bool set(const std::string& name, const std::string& mode) const override {
        const Output* o = nullptr;
        Outputs all = outputs();
        for (const auto& x : all)
            if (x.name == name) {
                o = &x;
                break;
            }
        if (!o) return false;
        auto r = exec({"hyprctl", "keyword", "monitor",
                       name + "," + mode + "Hz," + std::to_string(o->x) + "x" + std::to_string(o->y) + "," + fmt_g(o->scale)},
                      10);
        std::string low = r.out;
        for (auto& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return r.rc == 0 && low.find("ok") != std::string::npos;
    }
};
struct Mutter : Backend {
    Mutter() {
        label = "GNOME";
        tool = "gdbus";
    }
    static std::vector<std::string> call_base() {
        return {"gdbus",
                "call",
                "--session",
                "--dest",
                "org.gnome.Mutter.DisplayConfig",
                "--object-path",
                "/org/gnome/Mutter/DisplayConfig",
                "--method"};
    }
    std::optional<MutterState> state() const {
        auto c = call_base();
        c.push_back("org.gnome.Mutter.DisplayConfig.GetCurrentState");
        auto r = exec(c, 6);
        return r.rc == 0 ? parse_mutter(r.out) : std::nullopt;
    }
    Outputs outputs() const override {
        auto s = state();
        return s ? s->outputs : Outputs{};
    }
    static std::string py_float(double v) { return Json(v).dump(); }  // Python's repr
    bool set(const std::string& name, const std::string& mode) const override {
        auto st = state();
        if (!st || !st->current.count(name)) return false;
        std::string items;
        for (const auto& lm : st->logical) {
            std::string mons;
            for (size_t i = 0; i < lm.monitors.size(); i++) {
                const std::string& c = lm.monitors[i];
                auto it = st->current.find(c);
                mons += (i ? ", " : "") + std::string("('") + c + "', '" +
                        (c == name ? mode : (it == st->current.end() ? std::string() : it->second)) + "', @a{sv} {})";
            }
            items += (items.empty() ? "" : ", ") + std::string("(") + std::to_string(lm.x) + ", " + std::to_string(lm.y) + ", " +
                     py_float(lm.scale) + ", uint32 " + std::to_string(lm.transform) + ", " + (lm.primary ? "true" : "false") +
                     ", [" + mons + "])";
        }
        auto c = call_base();  // 1: for now only. Nothing is written for the next login.
        for (auto& s :
             std::vector<std::string>{"org.gnome.Mutter.DisplayConfig.ApplyMonitorsConfig",
                                      "uint32 " + std::to_string(st->serial), "uint32 1", "[" + items + "]", "@a{sv} {}"})
            c.push_back(s);
        return exec(c, 10).rc == 0;
    }
};

inline std::vector<std::string> desktops(const std::map<std::string, std::string>& env) {
    std::vector<std::string> out;
    auto it = env.find("XDG_CURRENT_DESKTOP");
    if (it == env.end()) return out;
    std::string cur;
    auto push = [&] {
        size_t a = cur.find_first_not_of(" \t"), b = cur.find_last_not_of(" \t");
        if (a != std::string::npos) {
            std::string d = cur.substr(a, b - a + 1);
            for (auto& c : d) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            out.push_back(d);
        }
        cur.clear();
    };
    for (char c : it->second) {
        if (c == ':')
            push();
        else
            cur += c;
    }
    push();
    return out;
}
inline std::string env_get(const std::map<std::string, std::string>& env, const char* k) {
    auto it = env.find(k);
    return it == env.end() ? "" : it->second;
}
inline std::string session_type(const std::map<std::string, std::string>& env) {
    std::string t = env_get(env, "XDG_SESSION_TYPE");
    for (auto& c : t) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (t == "wayland" || t == "x11") return t;
    if (!env_get(env, "WAYLAND_DISPLAY").empty()) return "wayland";
    return !env_get(env, "DISPLAY").empty() ? "x11" : "";
}
inline std::string package_of(const std::string& tool) {
    if (tool == "kscreen-doctor") return "kscreen or libkscreen";
    if (tool == "xrandr") return "xrandr (x11-xserver-utils)";
    if (tool == "gdbus") return "glib2 or libglib2.0-bin";
    if (tool == "wlr-randr") return "wlr-randr";
    return "hyprland";
}
// The backend that fits this desktop, and why none does (reason is empty when one does).
inline std::unique_ptr<Backend> choose(const std::map<std::string, std::string>& env, const Which& which, const Run& run,
                                       std::string& reason) {
    reason.clear();
    auto ds = desktops(env);
    std::string sess = session_type(env);
    auto has = [&](const char* d) { return std::find(ds.begin(), ds.end(), d) != ds.end(); };
    std::string name;
    for (size_t i = 0; i < ds.size(); i++) name += (i ? "/" : "") + ds[i];
    if (name.empty()) name = "this desktop";
    if (sess.empty()) {
        reason = "No display session was found, so there is no screen to change.";
        return nullptr;
    }
    std::unique_ptr<Backend> b;
    if (has("kde"))
        b = std::make_unique<KScreen>();
    else if (sess == "wayland" && has("gnome"))
        b = std::make_unique<Mutter>();
    else if (has("hyprland") || !env_get(env, "HYPRLAND_INSTANCE_SIGNATURE").empty())
        b = std::make_unique<Hyprland>();
    else if (sess == "wayland") {
        if (has("cosmic")) {
            reason = "COSMIC does not offer a way to change the refresh rate yet.";
            return nullptr;
        }
        if (!which("wlr-randr")) {
            reason =
                name +
                " on Wayland has no known way to change the refresh rate, unless it is a wlroots one (Sway, River...) and wlr-randr is installed.";
            return nullptr;
        }
        b = std::make_unique<WlrRandR>();
    } else
        b = std::make_unique<XRandR>();
    if (!which(b->tool)) {
        reason = b->tool + " is not installed (" + package_of(b->tool) + "); it is how the refresh rate is changed on " +
                 b->label + ".";
        return nullptr;
    }
    b->run = run;
    return b;
}

// Switch and restore. `save` keeps the undo information where a crash can find it.
class FrameRate {
public:
    std::optional<std::pair<std::string, std::string>> undo;  // (screen name, mode id)
    std::string reason;
    FrameRate(const std::map<std::string, std::string>& env, Which which, Run run,
              std::function<void(const std::string&)> save = nullptr)
        : save_(save ? std::move(save) : [](const std::string&) {}) {
        backend_ = choose(env, which, run, reason);
    }
    bool available() const { return backend_ != nullptr; }
    std::string label() const { return backend_ ? backend_->label : ""; }
    // Switch for `fps`. A short message, "" when nothing changed.
    std::string apply(double fps) {
        if (!backend_) return "";
        Outputs outs = backend_->outputs();
        if (outs.empty()) return "";
        Output out = outs[0];
        if (undo && undo->first == out.name) {  // already switched: choose from the modes, at the original size
            for (const auto& m : out.modes)
                if (m.id == undo->second) {
                    out.w = m.w;
                    out.h = m.h;
                    break;
                }
        }
        std::string mode = pick_mode(out, fps);
        if (mode.empty() || mode == out.mode) return "";
        if (!undo) {
            undo = std::make_pair(out.name, out.mode);
            Json a = Json::array();
            a.push(Json(out.name));
            a.push(Json(out.mode));
            save_(a.dump());
        }
        if (!backend_->set(out.name, mode)) return "";
        double hz = 0;
        for (const auto& m : out.modes)
            if (m.id == mode) {
                hz = m.hz;
                break;
            }
        return "Screen set to " + fmt_g(hz) + " Hz";
    }
    std::string restore() {
        if (!undo || !backend_) return "";
        auto u = *undo;
        undo.reset();
        save_("");
        return backend_->set(u.first, u.second) ? "Screen back to normal" : "";
    }
    // After a crash: put back what the last run changed.
    std::string restore_saved(const std::string& saved) {
        auto j = Json::parse(saved);
        if (!j || !j->is_array() || j->size() != 2) return "";
        undo = std::make_pair(j->at(0).is_string() ? j->at(0).str() : j->at(0).dump(),
                              j->at(1).is_string() ? j->at(1).str() : j->at(1).dump());
        return restore();
    }

private:
    std::unique_ptr<Backend> backend_;
    std::function<void(const std::string&)> save_;
};

}  // namespace afr
}  // namespace arm
