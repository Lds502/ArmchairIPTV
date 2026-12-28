// Runs the scenarios of make_tmdb_cases.py through core/tmdb.h.
#include <filesystem>
#include <fstream>
#include <sstream>
#include "../core/tmdb.h"
using namespace arm;
using namespace arm::tmdb;

static std::string read_file(const std::filesystem::path& p) { std::ifstream f(p, std::ios::binary); std::stringstream ss; ss << f.rdbuf(); return ss.str(); }
static std::string path_of(const std::string& url) {
    size_t a = url.find("://"); a = url.find('/', a + 3); size_t q = url.find('?', a);
    return url.substr(a, q == std::string::npos ? std::string::npos : q - a);
}
static std::string query_of(const std::string& url, const std::string& key) {
    size_t q = url.find('?'); if (q == std::string::npos) return "";
    std::string qs = url.substr(q + 1); size_t i = 0;
    while (i <= qs.size()) {
        size_t amp = qs.find('&', i); if (amp == std::string::npos) amp = qs.size();
        std::string kv = qs.substr(i, amp - i); size_t eq = kv.find('=');
        if (eq != std::string::npos && url_unquote_plus(kv.substr(0, eq)) == key) return url_unquote_plus(kv.substr(eq + 1));
        i = amp + 1;
    }
    return "";
}
static std::vector<std::string> split(const std::string& s, char c) { std::vector<std::string> o; size_t a = 0; while (true) { size_t b = s.find(c, a); if (b == std::string::npos) { o.push_back(s.substr(a)); break; } o.push_back(s.substr(a, b - a)); a = b + 1; } return o; }
static std::optional<long long> opt_ll(const Json& j) { if (j.is_null()) return std::nullopt; return static_cast<long long>(j.number()); }

int main(int, char** argv) {
    std::ifstream f(argv[1]); std::stringstream ss; ss << f.rdbuf();
    auto parsed = Json::parse(ss.str());
    if (!parsed) return 2;
    const Json top = *parsed; Json out = Json::array();
    for (const auto& c : top.items()) {
        Json res = Json::array();
        auto ok = [&](const Json& v) { Json r = Json::object(); r.set("ok", v); res.push(r); };
        auto err = [&](const std::string& n) { Json r = Json::object(); r.set("err", Json(n)); res.push(r); };
        try {
            if (c.get("type").str() == "pure") {
                { const Json a = c.get("names"); for (const auto& n : a.items()) { auto [t, y] = search_title(n); Json o = Json::array(); o.push(Json(t)); o.push(y ? Json(static_cast<int64_t>(*y)) : Json()); ok(o); } }
                { const Json a = c.get("titles"); for (const auto& t : a.items()) ok(Json(generic_episode_title(t))); }
                { const Json a = c.get("picks"); for (const auto& p : a.items()) ok(pick(p.at(0), p.at(1), p.at(2).str())); }
                { const Json a = c.get("merges"); for (const auto& p : a.items()) ok(merge_detail(p.at(0), p.at(1), p.at(2).str())); }
                { const Json a = c.get("eps");
                  for (const auto& p : a.items()) {
                      std::vector<Json> eps; { const Json e = p.at(0); for (const auto& x : e.items()) eps.push_back(x); }
                      Seasons s; { const Json sj = p.at(1); for (const auto& skv : sj.members()) { const Json inner = skv.second; for (const auto& nkv : inner.members()) s[std::stoll(skv.first)][std::stoll(nkv.first)] = nkv.second; } }
                      try { Json o = Json::array(); for (auto& e : merge_episodes(eps, s, p.at(2).str())) o.push(e); ok(o); } catch (const std::exception&) { err("x"); }
                  } }
            } else {
                const Json w = c.get("world"); const Json errors = w.get("errors"), search = w.get("search"), details = w.get("details"), seasons = w.get("seasons");
                std::vector<std::string> log; double clk = 1790000000.0;
                auto fetch = [&](const std::string& url) -> Json {
                    std::string l = url; size_t k = l.find("api_key="); if (k != std::string::npos) l.replace(k, 8, "K=");
                    log.push_back(l);
                    std::string path = path_of(url);
                    for (const auto& kv : errors.members()) if (path.find(kv.first) != std::string::npos) throw TmdbError(kv.second.str());
                    if (path.size() >= 16 && path.compare(path.size() - 16, 16, "/3/configuration") == 0) { Json o = Json::object(); o.set("images", Json::object()); return o; }
                    if (path.rfind("/3/search/", 0) == 0) {
                        std::string q = query_of(url, "query");
                        const Json* r = search.find(q);
                        if (!r) return Json();
                        Json o = Json::object(); o.set("results", *r); return o;
                    }
                    auto parts = split(path, '/');
                    if (parts.size() >= 6 && parts[2] == "tv" && parts[4] == "season") return seasons.get("tv:" + parts[3] + ":" + parts[5]);
                    return details.get(parts[2] + ":" + parts[3]);
                };
                std::string dir;
                if (c.get("cache").truthy()) { dir = (std::filesystem::temp_directory_path() / ("tmc" + std::to_string(rand()) + "_" + std::to_string(out.size()))).string(); std::filesystem::create_directories(dir); }
                auto mk = [&](const std::string& lang, const std::string& key) { return std::make_unique<Tmdb>(key, lang, dir, fetch, [&] { return clk; }); };
                auto t = mk(c.get("lang").str(), c.get("key").str());
                const Json ops = c.get("ops");
                for (const auto& op : ops.items()) {
                    std::string k = op.at(0).str();
                    try {
                        Json r;
                        if (k == "for_title") r = t->for_title(op.at(1).str(), op.at(2), opt_ll(op.at(3)), op.at(4));
                        else if (k == "for_episodes") { std::vector<long long> sn; { const Json a = op.at(3); for (const auto& x : a.items()) sn.push_back(static_cast<long long>(x.number())); } r = t->for_episodes(op.at(1), opt_ll(op.at(2)), sn, op.at(3 + 1)); }
                        else if (k == "find") r = t->find(op.at(1).str(), op.at(2).str(), opt_ll(op.at(3)));
                        else if (k == "details") r = t->details(op.at(1).str(), op.at(2));
                        else if (k == "season") r = t->season(op.at(1), static_cast<long long>(op.at(2).number()));
                        else if (k == "check") r = Json(t->check());
                        else if (k == "advance") clk += op.at(1).number();
                        else if (k == "reopen") { t = mk(op.at(1).str(), op.at(2).str()); r = Json::array(); r.push(Json(t->key)); r.push(Json(t->lang)); }
                        else if (k == "search_title") { auto [tt, y] = search_title(op.at(1)); r = Json::array(); r.push(Json(tt)); r.push(y ? Json(static_cast<int64_t>(*y)) : Json()); }
                        ok(r);
                    } catch (const TmdbError&) { err("TmdbError"); } catch (const std::exception&) { err("x"); }
                }
                { Json r = Json::object(); Json l = Json::array(); for (auto& s : log) l.push(Json(s)); r.set("log", l); res.push(r); }
                if (!dir.empty()) {
                    std::vector<std::string> names; for (auto& e : std::filesystem::directory_iterator(dir)) names.push_back(e.path().filename().string());
                    std::sort(names.begin(), names.end());
                    Json files = Json::object(); for (auto& n : names) files.set(n, Json(read_file(std::filesystem::path(dir) / n)));
                    Json r = Json::object(); r.set("files", files); res.push(r);
                    std::filesystem::remove_all(dir);
                }
            }
        } catch (const std::exception& e) { Json r = Json::object(); r.set("err", Json("x")); res.push(r); }
        out.push(res);
    }
    std::puts(out.dump(true).c_str());
    return 0;
}
