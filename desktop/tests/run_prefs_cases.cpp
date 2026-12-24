// Runs the calls of make_prefs_cases.py through the C++ prefs.
#include <fstream>
#include <sstream>
#include "../core/prefs.h"
using namespace arm;
using namespace arm::prefs;

static Json strs(const std::vector<std::string>& v) { Json a = Json::array(); for (auto& x : v) a.push(Json(x)); return a; }
static std::vector<std::string> to_strs(const Json& j) { std::vector<std::string> o; const Json jj = j; for (const auto& x : jj.items()) o.push_back(x.str()); return o; }
static const Pairs& choices_of(const std::string& id) { const Pairs* oc = own_choices(id); return oc ? *oc : by_id(id)->choices; }

int main(int, char** argv) {
    std::ifstream f(argv[1]);
    std::stringstream ss; ss << f.rdbuf();
    auto cases = Json::parse(ss.str());
    if (!cases) { std::fprintf(stderr, "bad cases\n"); return 2; }
    Json out = Json::array();
    const Json top = *cases;
    const Json citems = top;
    for (const auto& c : citems.items()) {
        std::string fn = c.at(0).str();
        auto a = [&](size_t i) { return c.at(i + 1); };
        Json r = Json::object();
        try {
            Json v;
            if (fn == "rows_for") { v = Json::array(); for (const auto& row : rows_for(a(0).str())) v.push(row_json(row)); }
            else if (fn == "page_info") { const Page* p = page_info(a(0).str()); if (p) { v = Json::array(); v.push(Json(p->id)); v.push(Json(p->label)); v.push(Json(p->help)); } }
            else if (fn == "step") v = Json(step(choices_of(a(0).str()), a(1).str(), static_cast<int>(a(2).number())));
            else if (fn == "label_of") v = Json(label_of(choices_of(a(0).str()), a(1).str()));
            else if (fn == "audio_filter") v = Json(audio_filter(a(0).str(), a(1).number(), static_cast<int>(a(2).number())));
            else if (fn == "audio_settings") { auto p = audio_settings(a(0)); v = Json::array(); v.push(Json(p.first)); v.push(Json(p.second)); }
            else if (fn == "mpv_options") v = mpv_options(a(0));
            else if (fn == "describe_library") v = Json(describe_library(a(0)));
            else if (fn == "describe_account") v = Json(describe_account(a(0), a(1).number()));
            else if (fn == "rec_folders") v = strs(rec_folders(a(0).str(), a(1).str(), to_strs(a(2))));
            else if (fn == "tidy_path") v = Json(tidy_path(a(0).str(), a(1).str()));
            else if (fn == "text_hint") { auto h = text_hint(a(0).str()); v = Json::array(); v.push(Json(h.first)); v.push(Json(h.second)); }
            else if (fn == "parse_prefixes") v = strs(parse_prefixes(a(0).str()));
            else if (fn == "clean_with") v = Json(clean_with(a(0).str(), to_strs(a(1))));
            else if (fn == "group_order_for") v = Json(group_order_for(a(0).str()));
            else if (fn == "is_light") v = Json(is_light(a(0).str(), static_cast<int>(a(1).number()), static_cast<int>(a(2).number())));
            else if (fn == "order_channels") {
                std::vector<Json> rows; { const Json aa = a(0); for (const auto& x : aa.items()) rows.push_back(x); }
                std::set<std::string> favs; { const Json aa = a(2); for (const auto& x : aa.items()) favs.insert(x.dump()); }
                v = Json::array(); for (auto& x : order_channels(rows, a(1).str(), favs, a(3).truthy())) v.push(x);
            }
            else if (fn == "surround_pick") { auto p = surround_pick(a(0), a(1).str()); v = p ? Json(static_cast<int64_t>(*p)) : Json(); }
            else if (fn == "describe_totals") v = Json(describe_totals(static_cast<long long>(a(0).number()), static_cast<long long>(a(1).number()), static_cast<long long>(a(2).number())));
            else if (fn == "parse_totals") v = parse_totals(a(0).str());
            else if (fn == "clean_hex") v = Json(clean_hex(a(0).str()));
            else if (fn == "set_fonts") { set_fonts(to_strs(a(0))); v = Json(); }
            else throw std::runtime_error("unknown " + fn);
            r.set("ok", v);
        } catch (const std::exception&) { r.set("err", Json(1)); }
        out.push(r);
    }
    std::puts(out.dump(true).c_str());
    return 0;
}
