// Extra details from TMDB (themoviedb.org): the description, cast, director, genres, rating and backdrop of a movie or show, and
// each episode's title, description, picture, length and air date (tmdb.py). Needs the person's own TMDB API key (v3). Everything
// is asked for once and kept on disk, so a title is looked up one time, not on every visit.
#pragma once
#include "title_variants.h"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>
#include "box_logic.h"
#include "client_logic.h"
#include "http.h"
#include "player_logic.h"
#include "prefs.h"
#include "sha1.h"

namespace arm {
namespace tmdb {

inline const char* API = "https://api.themoviedb.org/3";
inline const char* IMG = "https://image.tmdb.org/t/p/";
constexpr double DAY = 86400, KEEP = 30 * DAY,
                 KEEP_MISSING = 2 * DAY;  // what was found stays this long; "not on TMDB" is asked again sooner
inline const std::vector<std::string> DETAIL_FIELDS = {"plot",   "cast", "director", "genre",
                                                       "rating", "year", "duration", "backdrop"};
// (the title's IMDb number, "tt0111161", is also in what details() returns as "imdb"; it is not a detail to merge)

// Something the person can act on: a key TMDB refuses, or no way to reach it.
struct TmdbError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// A short reason for a failed request. Never the address, which carries the API key.
inline std::string why(const std::string& what, const std::string& type_name = "RequestException") {
    std::string t = py_lower(what);
    static const std::pair<const char*, const char*> R[] = {
        {"resolve", "the name api.themoviedb.org can't be looked up (DNS)"},
        {"name or service", "the name api.themoviedb.org can't be looked up (DNS)"},
        {"refused", "the connection was refused"},
        {"reset", "the connection was reset"},
        {"unreachable", "the network is unreachable"},
        {"timed out", "it timed out"},
        {"certificate", "the security certificate was not accepted"},
        {"proxy", "the proxy refused it"}};
    for (auto& r : R)
        if (t.find(r.first) != std::string::npos) return r.second;
    return type_name;
}

// ---- names
inline const prefs::Rx& rx_tags() {
    static prefs::Rx r("[\\[\\{][^\\]\\}]*[\\]\\}]", 0);
    return r;
}
inline const prefs::Rx& rx_year() {
    static prefs::Rx r("\\((19\\d\\d|20\\d\\d)\\)", 0);
    return r;
}
inline const prefs::Rx& rx_trail() {
    static prefs::Rx r("\\s*\\((?:[A-Z]{2,3}|multi[- ]?subs?|dual audio|dubbed|subbed|uhd|4k|hd)\\)\\s*$", PCRE2_CASELESS);
    return r;
}
inline const prefs::Rx& rx_prefix() {
    static prefs::Rx r("^\\s*[A-Z0-9][A-Z0-9+&-]{0,9}\\s*(?:[-:|]\\s+|\\|\\s*)", 0);
    return r;
}
inline const prefs::Rx& rx_episode() {
    static prefs::Rx r("\\s*-?\\s*S\\d{1,3}\\s*E\\d{1,4}\\b.*$", PCRE2_CASELESS);
    return r;
}
inline const prefs::Rx& rx_ws() {
    static prefs::Rx r("\\s+", 0);
    return r;
}
inline const prefs::Rx& rx_generic() {
    static prefs::Rx r("^\\s*(?:episode|ep\\.?|folge|\\x{e9}pisode|episodio)\\s*\\d+\\s*$", PCRE2_CASELESS);
    return r;
}
inline const prefs::Rx& rx_generic2() {
    static prefs::Rx r("\\bS\\d{1,3}\\s*E\\d{1,4}\\b.*-\\s*(?:episode\\s*\\d+)?\\s*$", PCRE2_CASELESS);
    return r;
}
inline std::string strip_chars(const std::string& s, const std::string& chars) {
    auto v = to_cps(s), c = to_cps(chars);
    size_t a = 0, b = v.size();
    auto in = [&](char32_t x) {
        for (auto y : c)
            if (x == y) return true;
        return false;
    };
    while (a < b && in(v[a])) a++;
    while (b > a && in(v[b - 1])) b--;
    return from_cps(v, a, b);
}

// A provider's name for a title ("EN - This City Is Ours (2025) (GB)") as something TMDB can find: ("This City Is Ours", 2025).
inline std::pair<std::string, std::optional<long long>> search_title(const Json& name) {
    std::string s = rx_tags().replace(py_str(or_(name, Json(""))), " ");
    for (int i = 0; i < 3; i++) {  // "4K-A+ - ", "EN - ", "AMZ | "
        std::string t = rx_prefix().sub(s, 1);
        if (t == s || py_strip(t).empty()) break;
        s = t;
    }
    std::optional<long long> year;
    if (auto m = rx_year().match_at(s)) {
        year = py_int(Json(s.substr((*m)[1].first, (*m)[1].second - (*m)[1].first)));
        s = s.substr(0, (*m)[0].first) + " " + s.substr((*m)[0].second);
    }
    s = rx_episode().sub(s, 0);
    for (int i = 0; i < 3; i++) {
        std::string t = rx_trail().sub(s, 0);
        if (t == s) break;
        s = t;
    }
    s = strip_chars(rx_ws().replace(s, " "), " -:|");
    return {s, year};
}

// A title that only says which episode it is ("Episode 3", or the show's name and S01E03).
inline bool generic_episode_title(const Json& title) {
    std::string t = py_strip(py_str(or_(title, Json(""))));
    return t.empty() || rx_generic().match_at(t, 0, true) || rx_generic2().match_at(t).has_value();
}

// ---- merging
// One detail from the provider ("mine") and TMDB ("theirs"): "fill" keeps the provider's when it has one, "prefer" takes TMDB's
// when it has one.
inline Json pick(const Json& mine, const Json& theirs, const std::string& mode) {
    bool have_mine = !py_strip(py_str(or_(mine, Json("")))).empty(),
         have_theirs = !py_strip(py_str(or_(theirs, Json("")))).empty();
    if (mode == "prefer") return have_theirs ? theirs : mine;
    return have_mine ? mine : (have_theirs ? theirs : mine);
}
// The fields of a movie or show to change: only those where the result differs from `base`.
inline Json merge_detail(const Json& base, const Json& tm, const std::string& mode) {
    Json out = Json::object();
    for (auto& k : DETAIL_FIELDS) {
        Json v = pick(base.find(k) ? base.get(k) : Json(""), tm.find(k) ? tm.get(k) : Json(""), mode);
        if (py_str(or_(v, Json(""))) != py_str(or_(base.find(k) ? base.get(k) : Json(""), Json("")))) out.set(k, v);
    }
    return out;
}
using Seasons = std::map<long long, std::map<long long, Json>>;
inline std::string replace_all(std::string s, const std::string& a, const std::string& b) {
    size_t p = 0;
    while ((p = s.find(a, p)) != std::string::npos) {
        s.replace(p, a.size(), b);
        p += b.size();
    }
    return s;
}
// The provider's episodes with TMDB's title, description, picture, length and air date laid in. Episodes TMDB doesn't know are
// left as they are.
inline std::vector<Json> merge_episodes(const std::vector<Json>& eps, const Seasons& seasons, const std::string& mode) {
    std::vector<Json> out;
    for (const auto& e0 : eps) {
        long long sn = py_int(or_(e0.get("season"), Json(0))).value(), en = py_int(or_(e0.get("num"), Json(0))).value();
        auto si = seasons.find(sn);
        const Json* t = nullptr;
        if (si != seasons.end()) {
            auto ei = si->second.find(en);
            if (ei != si->second.end() && ei->second.truthy()) t = &ei->second;
        }
        if (!t) {
            out.push_back(e0);
            continue;
        }
        Json e = e0;
        auto g = [&](const Json& o, const char* k) { return o.find(k) ? o.get(k) : Json(""); };
        e.set("plot", pick(g(e, "plot"), g(*t, "plot"), mode));
        if (mode == "prefer" && t->get("title").truthy())
            e.set("title", t->get("title"));
        else if (generic_episode_title(g(e, "title")) && t->get("title").truthy())
            e.set("title", t->get("title"));
        if (t->get("still").truthy() &&
            (mode == "prefer" ||
             !e.get("own_picture").truthy())) {  // a picture the provider gave for this episode stays in "fill"
            e.set("icon", Json(replace_all(py_str(t->get("still")), "{size}", "w300")));
            e.set("big", Json(replace_all(py_str(t->get("still")), "{size}", "w780")));
        }
        e.set("dur", pick(g(e, "dur"), g(*t, "dur"), mode));
        e.set("air", pick(g(e, "air"), g(*t, "air"), mode));
        out.push_back(e);
    }
    return out;
}

inline std::string minutes_text(const Json& n0) {
    auto n = py_int(n0);
    if (!n || *n <= 0) return "";
    char b[64];
    if (*n >= 60)
        std::snprintf(b, sizeof b, "%lldh %02lldm", *n / 60, *n % 60);
    else
        std::snprintf(b, sizeof b, "%lldm", *n);
    return b;
}
// urllib.parse.quote_plus
inline std::string quote_plus(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string o;
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '_' || c == '.' || c == '-' || c == '~')
            o += static_cast<char>(c);
        else if (c == ' ')
            o += '+';
        else {
            o += '%';
            o += hex[c >> 4];
            o += hex[c & 15];
        }
    }
    return o;
}
inline std::string urlencode(const std::vector<std::pair<std::string, std::string>>& q) {
    std::string o;
    for (auto& kv : q) {
        if (!o.empty()) o += "&";
        o += quote_plus(kv.first) + "=" + quote_plus(kv.second);
    }
    return o;
}

// Asks TMDB, keeping every answer in `cache_dir` so the next ask costs nothing.
class Tmdb {
public:
    using Fetch = std::function<Json(const std::string&)>;
    using Params = std::vector<std::pair<std::string, std::string>>;
    std::string key, lang;
    Tmdb(const std::string& key_, const std::string& lang_ = "en-GB", const std::string& cache_dir = "", Fetch fetch = nullptr,
         std::function<double()> now = nullptr, HttpTransport* http = nullptr)
        : key(py_strip(key_)), lang(lang_.empty() ? "en-GB" : lang_), fetch_(std::move(fetch)), now_(std::move(now)),
          http_(http) {
        if (!now_) now_ = [] { return static_cast<double>(std::time(nullptr)); };
        if (!fetch_) fetch_ = [this](const std::string& u) { return http_get(u); };
        if (!cache_dir.empty()) {
            std::error_code ec;
            std::filesystem::create_directories(cache_dir, ec);
            if (!ec) dir_ = cache_dir;
        }
    }

    // One request. Says why when it can't get through.
    Json http_get(const std::string& url) {
        if (!http_) throw TmdbError("Can't reach TMDB: no way to make a request");
        HttpRequest r;
        r.url = url;
        r.headers = {{"Accept", "application/json"}, {"User-Agent", "ArmchairIPTV"}};
        r.connect_timeout = 10;
        r.read_timeout = 10;
        HttpResponse resp;
        try {
            resp = http_->send(r);
        } catch (const NetError& e) {
            std::string low = py_lower(e.what());
            if (low.find("ssl") != std::string::npos || low.find("certificate") != std::string::npos)
                throw TmdbError("Can't reach TMDB: a secure connection failed (" + why(e.what(), "SSLError") + ")");
            if (e.kind == "Timeout")
                throw TmdbError("Can't reach TMDB: it didn't answer in time (a VPN or firewall may be blocking it)");
            throw TmdbError("Can't reach TMDB: " + why(e.what(), e.kind));
        }
        if (resp.status == 401) throw TmdbError("TMDB does not accept that API key");
        if (resp.status == 404) return Json();
        if (resp.status == 429) throw TmdbError("TMDB says too many requests, try again in a moment");
        if (resp.status != 200) throw TmdbError("TMDB answered " + std::to_string(resp.status));
        auto j = Json::parse(resp.body);
        if (!j) throw TmdbError("TMDB sent something that isn't an answer");
        return *j;
    }

    // The decoded answer for `path`, from disk when it is there and not stale.
    Json get(const std::string& path, Params params = {}) {
        Params q;
        std::stable_sort(params.begin(), params.end(), [](auto& a, auto& b) { return a < b; });
        for (auto& kv : params)
            if (!kv.second.empty()) q.push_back(kv);
        q.push_back({"language", lang});
        std::string shown = std::string(API) + path + "?" + urlencode(q);  // what is kept: no key in it
        std::filesystem::path f = file_for(shown);
        if (!f.empty() && std::filesystem::exists(f)) {
            std::ifstream in(f, std::ios::binary);
            std::stringstream ss;
            ss << in.rdbuf();
            auto hit = Json::parse(ss.str());
            if (hit && hit->is_object()) {
                double age = now_() - py_float(or_(hit->get("t"), Json(0))).value_or(0);
                if (age < (hit->get("d").is_null() ? KEEP_MISSING : KEEP)) return hit->get("d");
            }
        }
        Params q2 = q;
        q2.push_back({"api_key", key});
        Json data = fetch_(std::string(API) + path + "?" + urlencode(q2));
        if (!f.empty()) {
            try {
                Json o = Json::object();
                o.set("t", Json(now_()));
                o.set("d", data);
                std::filesystem::path tmp = f;
                tmp.replace_extension(".tmp");
                {
                    std::ofstream out(tmp, std::ios::binary);
                    out << o.dump();
                }
                std::filesystem::rename(tmp, f);
            } catch (...) {
            }
        }
        return data;
    }
    // "" when the key works, else what is wrong with it.
    std::string check() {
        try {
            fetch_(std::string(API) + "/configuration?api_key=" + url_quote(key));
            return "";
        } catch (const TmdbError& e) {
            return e.what();
        }
    }

    // TMDB's number for a "movie" or "tv" title, or none.
    Json find(const std::string& kind, const std::string& title, std::optional<long long> year = std::nullopt) {
        if (title.empty()) return Json();
        std::string ykey = kind == "tv" ? "first_air_date_year" : "year";
        std::vector<std::optional<long long>> ys = (year && *year) ? std::vector<std::optional<long long>>{year, std::nullopt}
                                                                   : std::vector<std::optional<long long>>{std::nullopt};
        for (auto& y : ys) {
            Params p = {{"query", title}, {"include_adult", "false"}};
            if (y && *y) p.push_back({ykey, std::to_string(*y)});
            Json data = get("/search/" + kind, p);
            Json results = or_(or_(data, Json::object()).get("results"), Json::array());
            if (results.truthy()) {
                Json b = best(results, year);
                if (year && *year) {  // a year is known: another year's namesake is not this title (better no picture than somebody else's)
                    auto by = year_of(b);
                    if (!by || *by < *year - 1 || *by > *year + 1) continue;
                }
                return b.get("id");
            }
        }
        return Json();
    }
    static Json best(const Json& results, std::optional<long long> year) {
        auto yr = [](const Json& r) -> std::optional<long long> {
            std::string d = py_str(or_(or_(r.get("release_date"), r.get("first_air_date")), Json("")));
            std::string h = cp_prefix(d, 4);
            if (h.empty()) return std::nullopt;
            for (char c : h)
                if (c < '0' || c > '9') return std::nullopt;
            return py_int(Json(h));
        };
        const Json rs = results;
        if (year && *year) {
            for (const auto& r : rs.items())
                if (yr(r) == year) return r;
            for (const auto& r : rs.items()) {
                auto y = yr(r);
                if (y && (*y == *year - 1 || *y == *year + 1)) return r;
            }
        }
        return rs.at(0);
    }

    // The fields in DETAIL_FIELDS (only the ones TMDB has) for one title.
    Json details(const std::string& kind, const Json& tmdb_id) {
        Json d = or_(get("/" + kind + "/" + py_str(tmdb_id), {{"append_to_response", "credits,external_ids"}}), Json::object());
        Json credits = or_(d.get("credits"), Json::object());
        std::string cast, director;
        {
            Json cl = credits.find("cast") ? credits.get("cast") : Json::array();
            int n = 0;
            std::vector<std::string> names;
            for (const auto& c : cl.items()) {
                if (n++ >= 8) break;
                if (c.get("name").truthy()) names.push_back(c.get("name").str());
            }
            for (size_t i = 0; i < names.size(); i++) cast += (i ? ", " : "") + names[i];
        }
        Json minutes;
        std::vector<std::string> dn;
        if (kind == "movie") {
            Json crew = or_(credits.get("crew"), Json::array());
            for (const auto& c : crew.items())
                if (py_eq(c.get("job"), Json("Director")) && c.get("name").truthy()) dn.push_back(c.get("name").str());
            minutes = d.get("runtime");
        } else {
            Json cb = or_(d.get("created_by"), Json::array());
            for (const auto& c : cb.items())
                if (c.get("name").truthy()) dn.push_back(c.get("name").str());
            Json runs = or_(d.get("episode_run_time"), Json::array());
            if (runs.truthy()) minutes = runs.at(0);
        }
        for (size_t i = 0; i < dn.size(); i++) director += (i ? ", " : "") + dn[i];
        std::string date = py_str(or_(or_(d.get("release_date"), d.get("first_air_date")), Json("")));
        Json votes = d.get("vote_average");
        std::string genre;
        {
            Json gl = or_(d.get("genres"), Json::array());
            bool first = true;
            for (const auto& g : gl.items())
                if (g.get("name").truthy()) {
                    genre += (first ? "" : ", ") + g.get("name").str();
                    first = false;
                }
        }
        Json out = Json::object();
        auto put = [&](const char* k, const Json& v) {
            if (v.truthy()) out.set(k, v);
        };
        put("plot", or_(d.get("overview"), Json("")));
        put("cast", Json(cast));
        put("director", Json(director));
        put("genre", Json(genre));
        put("rating", votes.truthy() ? Json(fmt_printf("%.1f", py_float(votes).value())) : Json(""));
        {  // movies carry it at the top, shows under external_ids
            Json ids = or_(d.get("external_ids"), Json::object());
            std::string tt = py_str(or_(or_(d.get("imdb_id"), ids.get("imdb_id")), Json("")));
            if (tt.size() > 2 && tt[0] == 't' && tt[1] == 't') put("imdb", Json(tt));
        }
        put("year", Json(cp_prefix(date, 4)));
        put("duration", Json(minutes_text(minutes)));
        put("backdrop",
            d.get("backdrop_path").truthy() ? Json(std::string(IMG) + "w1280" + py_str(d.get("backdrop_path"))) : Json(""));
        return out;
    }

    // One season's episodes by number: title, description, picture, length, air date.
    Json season(const Json& tv_id, long long number) {
        Json d = or_(get("/tv/" + py_str(tv_id) + "/season/" + std::to_string(number)), Json::object());
        Json out = Json::object();
        Json eps = or_(d.get("episodes"), Json::array());
        for (const auto& e : eps.items()) {
            Json n = e.get("episode_number");
            if (n.type() != Json::Int) continue;
            Json o = Json::object();
            o.set("title", or_(e.get("name"), Json("")));
            o.set("plot", or_(e.get("overview"), Json("")));
            o.set("still",
                  e.get("still_path").truthy() ? Json(std::string(IMG) + "{size}" + py_str(e.get("still_path"))) : Json(""));
            o.set("dur", Json(minutes_text(e.get("runtime"))));
            o.set("air", Json(cp_prefix(py_str(or_(e.get("air_date"), Json(""))), 10)));
            out.set(std::to_string(n.integer()), o);
        }
        return out;
    }

    // Everything TMDB has about a movie ("movie") or show ("tv") the provider calls `name`.
    Json for_title(const std::string& kind, const Json& name, std::optional<long long> year, const Json& known_id = Json()) {
        Json tid = to_id(known_id);
        if (tid.is_null()) {
            auto [title, y] = search_title(name);
            tid = find(kind, title, (year && *year) ? year : y);
        }
        return tid.truthy() ? details(kind, tid) : Json::object();
    }
    // {season: {episode: {...}}} for the seasons asked for.
    Json for_episodes(const Json& name, std::optional<long long> year, const std::vector<long long>& season_numbers,
                      const Json& known_id = Json()) {
        Json tid = to_id(known_id);
        if (tid.is_null()) {
            auto [title, y] = search_title(name);
            tid = find("tv", title, (year && *year) ? year : y);
        }
        if (tid.is_null()) return Json::object();
        Json out = Json::object();
        for (long long s : season_numbers)
            if (s >= 0) out.set(std::to_string(s), season(tid, s));
        return out;
    }
    // ---- the IMDb number of a title, for the poster grids: "tt0111161", or "" when it cannot be told safely.
    // A name is only taken when TMDB has a title spelled the same (its own or its original one); with a year known it has to be
    // that year or one either side; and when the choice is left to chance (no year, two equally popular titles of that name) the
    // answer is "" - a blank is better than somebody else's rating.
    static std::string loose(const std::string& s) {
        std::string o;
        for (unsigned char c : s) {
            if (c >= 'A' && c <= 'Z') o.push_back(static_cast<char>(c + 32));
            else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c >= 0x80) o.push_back(static_cast<char>(c));
        }
        return o;
    }
    static std::optional<long long> year_of(const Json& r) {
        std::string h = cp_prefix(py_str(or_(or_(r.get("release_date"), r.get("first_air_date")), Json(""))), 4);
        if (h.size() != 4) return std::nullopt;
        for (char c : h)
            if (c < '0' || c > '9') return std::nullopt;
        return py_int(Json(h));
    }
    // TMDB's number for the title the provider calls `title`, or none when it is not clear which one it is.
    Json find_sure(const std::string& kind, const std::string& title, std::optional<long long> year, double provider_rating) {
        if (title.empty()) return Json();
        std::string want = loose(title);
        if (want.empty()) return Json();
        std::string ykey = kind == "tv" ? "first_air_date_year" : "year";
        Params p = {{"query", title}, {"include_adult", "false"}};
        if (year && *year) p.push_back({ykey, std::to_string(*year)});
        Json data = get("/search/" + kind, p);
        Json results = or_(or_(data, Json::object()).get("results"), Json::array());
        struct C {
            Json id;
            double score, pop;
        };
        std::vector<C> ok;
        for (const auto& r : results.items()) {
            std::string a = loose(py_str(or_(r.get("title"), or_(r.get("name"), Json(""))))),
                        b = loose(py_str(or_(r.get("original_title"), or_(r.get("original_name"), Json("")))));
            if (a != want && b != want) continue;  // not the same name
            double score = 0;
            auto y = year_of(r);
            if (year && *year) {
                if (!y) continue;
                long long d = *y > *year ? *y - *year : *year - *y;
                if (d > 1) continue;  // the wrong year
                score += d == 0 ? 2 : 0;
            }
            double votes = py_float(or_(r.get("vote_average"), Json(0))).value_or(0);
            if (provider_rating > 0 && votes > 0 && std::fabs(votes - provider_rating) <= 0.5) score += 1;  // providers copy these
            ok.push_back({r.get("id"), score, py_float(or_(r.get("popularity"), Json(0))).value_or(0)});
        }
        if (ok.empty()) return Json();
        std::stable_sort(ok.begin(), ok.end(), [](const C& x, const C& y) { return x.score != y.score ? x.score > y.score : x.pop > y.pop; });
        if (ok.size() > 1 && ok[0].score == ok[1].score && !(year && *year) && ok[0].pop < 2 * ok[1].pop) return Json();  // a coin flip
        return to_id(ok[0].id);
    }
    // "tt0111161" for a "movie" or "tv" title the provider calls `name`, or "".
    std::string imdb_id(const std::string& kind, const Json& name, std::optional<long long> year, double provider_rating = 0) {
        auto [title, y] = search_title(name);
        Json tid;
        for (const auto& v : title_variants(title)) {  // "Name (Second name)": as given, without the brackets, then the second name
            tid = find_sure(kind, v, (year && *year) ? year : y, provider_rating);
            if (!tid.is_null()) break;
        }
        if (tid.is_null()) return "";
        Json d = kind == "movie" ? get("/movie/" + py_str(tid)) : get("/tv/" + py_str(tid) + "/external_ids");
        std::string tt = py_str(or_(or_(d, Json::object()).get("imdb_id"), Json("")));
        return (tt.size() > 2 && tt[0] == 't' && tt[1] == 't') ? tt : "";
    }
    static Json to_id(const Json& v) {
        auto n = py_int(Json(py_strip(py_str(v))));
        return (n && *n > 0) ? Json(static_cast<int64_t>(*n)) : Json();
    }

private:
    Fetch fetch_;
    std::function<double()> now_;
    HttpTransport* http_;
    std::filesystem::path dir_;
    std::filesystem::path file_for(const std::string& url) const {
        return dir_.empty() ? std::filesystem::path() : dir_ / (sha1_hex(url).substr(0, 24) + ".json");
    }
};

}  // namespace tmdb
}  // namespace arm
