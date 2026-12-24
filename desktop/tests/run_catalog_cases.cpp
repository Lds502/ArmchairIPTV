// Runs the cases of make_catalog_cases.py through the C++ catalogue logic and prints {"ok": ...} / {"err": ...} per case.
#include <fstream>
#include <sstream>
#include "../core/catalog_logic.h"
using namespace arm;

static Json arr(const std::vector<Json>& v) { Json a = Json::array(); for (auto& x : v) a.push(x); return a; }
static Json strs(const std::vector<std::string>& v) { Json a = Json::array(); for (auto& x : v) a.push(Json(x)); return a; }
static std::vector<Json> vec(const Json& a) { return a.is_array() ? a.items() : std::vector<Json>{}; }
static std::vector<std::string> svec(const Json& a) { std::vector<std::string> o; for (auto& x : vec(a)) o.push_back(py_str(x)); return o; }
static std::string S(const Json& j) { return j.is_string() ? j.str() : ""; }
static Json opt(const std::optional<double>& d) { return d ? Json(*d) : Json(); }

static Json run(const std::string& fn, const Json& a) {
    if (fn == "fill_gaps") return arr(fill_gaps(vec(a.at(0)), a.at(1).number(), a.at(2).number()));
    if (fn == "block_index") return Json(static_cast<int64_t>(block_index(vec(a.at(0)), a.at(1).number())));
    if (fn == "step_cursor") return opt(step_cursor(vec(a.at(0)), a.at(1).number(), static_cast<int>(a.at(2).integer())));
    if (fn == "half_hour") return Json(half_hour(a.at(0).number()));
    if (fn == "is_divider") return Json(is_divider(S(a.at(0))));
    if (fn == "chan_of") return chan_of(a.at(0));
    if (fn == "rebase_nums") { auto v = vec(a.at(0)); rebase_nums(v); return arr(v); }
    if (fn == "find_by_number") return Json(static_cast<int64_t>(find_by_number(vec(a.at(0)), a.at(1).integer())));
    if (fn == "order_vod_cats") return arr(order_vod_cats(vec(a.at(0)), S(a.at(1))));
    if (fn == "is_fav_id") return Json(is_fav_id(a.at(0)));
    if (fn == "art_url") return Json(a.size() > 1 ? art_url(S(a.at(0)), S(a.at(1))) : art_url(S(a.at(0))));
    if (fn == "shrink_art") return Json(a.size() > 1 ? shrink_art(S(a.at(0)), S(a.at(1))) : shrink_art(S(a.at(0))));
    if (fn == "scrub") return Json(scrub(S(a.at(0))));
    if (fn == "normal_mac") return Json(normal_mac(S(a.at(0))));
    if (fn == "split_guide_links") return strs(split_guide_links(S(a.at(0))));
    if (fn == "build_playlist") {
        std::string p[8] = {"", "", "", "", "auto", "", "", "never"};
        for (size_t i = 0; i < a.size() && i < 8; i++) p[i] = S(a.at(i));
        return build_playlist(p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7]);
    }
    if (fn == "server_clock_offset") return opt(server_clock_offset(a.at(0)));
    if (fn == "stream_note") return Json(stream_note(S(a.at(0)), a.at(1)));
    if (fn == "udp_proxy_url") return Json(udp_proxy_url(S(a.at(0)), S(a.at(1))));
    if (fn == "split_country") { auto r = split_country(S(a.at(0))); return strs({r.first, r.second}); }
    if (fn == "classify") return Json(classify(S(a.at(0))));
    if (fn == "group_label") return Json(group_label(S(a.at(0))));
    if (fn == "content_code") return Json(content_code(S(a.at(0))));
    if (fn == "group_categories") return arr(group_categories(vec(a.at(0)), svec(a.at(1)), S(a.at(2)), svec(a.at(3)), S(a.at(4))));
    if (fn == "category_rows") {
        if (a.size() <= 3) return arr(category_rows(vec(a.at(0)), S(a.at(1)), a.size() > 2 ? a.at(2).truthy() : true));
        return arr(category_rows(vec(a.at(0)), S(a.at(1)), a.at(2).truthy(), svec(a.at(3)), S(a.at(4)), svec(a.at(5)), S(a.at(6))));
    }
    if (fn == "trailer_url") return Json(trailer_url(a.at(0)));
    if (fn == "fmt_duration") return Json(fmt_duration(a.at(0)));
    if (fn == "file_info") return Json(file_info(S(a.at(0)), a.at(1)));
    if (fn == "file_rows") return arr(file_rows(S(a.at(0)), a.at(1)));
    if (fn == "vod_row") return vod_row(a.at(0), a.at(1).truthy());
    if (fn == "first_of") return Json(first_of(a.at(0)));
    if (fn == "clean_rating") return Json(clean_rating(a.at(0)));
    if (fn == "added_date") return Json(added_date(a.at(0)));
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
        catch (const SourceError& e) { r.set("err", std::string("SourceError: ") + e.what()); }
        catch (const std::exception& e) { r.set("err", std::string("C++: ") + e.what()); }
        out.push(r);
    }
    std::printf("%s\n", out.dump().c_str());
}
