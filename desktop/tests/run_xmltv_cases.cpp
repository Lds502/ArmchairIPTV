// Runs the documents of make_xmltv_cases.py through the C++ XMLTV reader.
#include <fstream>
#include <sstream>
#include "../core/epg_parse.h"
using namespace arm;

static std::string b64(const std::string& s) {
    static int T[256]; static bool init = false;
    if (!init) { for (int i = 0; i < 256; i++) T[i] = -1; const char* a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; for (int i = 0; i < 64; i++) T[static_cast<unsigned char>(a[i])] = i; init = true; }
    std::string o; int v = 0, bits = -8;
    for (unsigned char c : s) { if (T[c] < 0) continue; v = ((v & 0xFFFF) << 6) + T[c]; bits += 6; if (bits >= 0) { o += static_cast<char>((v >> bits) & 0xFF); bits -= 8; } }
    return o;
}
int main(int, char** argv) {
    std::ifstream f(argv[1]);
    std::stringstream ss; ss << f.rdbuf();
    auto cases = Json::parse(ss.str());
    if (!cases) { std::fprintf(stderr, "bad cases\n"); return 2; }
    Json out = Json::array();
    for (const auto& c : cases->items()) {
        Json r = Json::object();
        try {
            epg::GuideData g = epg::parse_xmltv(b64(c.get("b").str()), static_cast<int>(c.get("keep").number()), c.get("now").number());
            Json ids = Json::array();
            for (const auto& kv : g.by_id) {
                const auto& s = *kv.second;
                Json row = Json::array(), a = Json::array(), b = Json::array(), t = Json::array(), d = Json::array();
                row.push(Json(kv.first));
                for (size_t i = 0; i < s.size(); i++) { a.push(Json(static_cast<int64_t>(s.starts[i]))); b.push(Json(static_cast<int64_t>(s.stops[i]))); t.push(Json(std::string(s.title(i)))); d.push(Json(std::string(s.desc(i)))); }
                row.push(a); row.push(b); row.push(t); row.push(d);
                ids.push(row);
            }
            Json names = Json::array();
            for (const auto& kv : g.by_name) { Json p = Json::array(); p.push(Json(kv.first)); p.push(Json(kv.second)); names.push(p); }
            Json ok = Json::object(); ok.set("by_id", ids); ok.set("by_name", names);
            r.set("ok", ok);
        } catch (const std::exception&) { r.set("err", 1); }
        out.push(r);
    }
    std::puts(out.dump(true).c_str());
    return 0;
}
