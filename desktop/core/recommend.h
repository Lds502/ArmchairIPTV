// Recommendations: what to watch next, worked out from what you have watched (recommend.py). Everything stays on this computer.
#pragma once
#include <cmath>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <functional>
#include <list>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>
#include <unordered_map>
#include "catalog_logic.h"
#include "player_logic.h"
#include "prefs.h"
#include "settings.h"

namespace arm {
namespace rec {

inline const std::vector<std::string> KEEP = {"genre", "cast",   "director",
                                              "year",  "rating", "country"};  // what is learned about a title
inline const std::vector<std::pair<std::string, double>> FACET_W = {{"genre", 1.0},  {"director", 1.2}, {"cast", 0.6},
                                                                    {"decade", 0.3}, {"country", 1.0},  {"source", 0.5}};
constexpr double FOREIGN = 0.6;     // taken off a title whose country is known and is none of the countries you watch
constexpr int MIN_TITLES = 3;       // titles with real viewing before anything is suggested
constexpr double MIN_WEIGHT = 0.4;  // how much viewing makes a title count as "seen"
constexpr double HALF_LIFE = 90 * 86400.0;
constexpr double SAVE_EVERY = 30.0;  // seconds between writes while something plays

inline bool contains(const std::vector<std::string>& v, const std::string& s) {
    for (auto& x : v)
        if (x == s) return true;
    return false;
}

inline const prefs::Rx& split_rx() {
    static prefs::Rx r("[,/|;&]|\\band\\b");
    return r;
}
inline std::vector<std::string> split_list(const Json& value) {
    std::string text = py_str(or_(value, Json("")));
    std::vector<std::string> out;
    size_t pos = 0;
    auto take = [&](size_t a, size_t b) {
        std::string p = py_lower(py_strip(text.substr(a, b - a)));
        if (!p.empty() && cp_len(p) <= 40 && !contains(out, p)) out.push_back(p);
    };
    while (true) {
        auto m = split_rx().match_at(text, pos);
        if (!m) {
            take(pos, text.size());
            break;
        }
        auto [s, e] = (*m)[0];
        take(pos, s);
        if (e == s) {
            if (s >= text.size()) break;
            e = s + 1;
            while (e < text.size() && (static_cast<unsigned char>(text[e]) & 0xC0) == 0x80) e++;
        }  // cannot happen for this pattern
        pos = e;
    }
    return out;
}

inline const std::map<std::string, std::string>& country_names() {
    static const std::map<std::string, std::string> m = {{"uk", "gb"},
                                                         {"united kingdom", "gb"},
                                                         {"great britain", "gb"},
                                                         {"england", "gb"},
                                                         {"scotland", "gb"},
                                                         {"wales", "gb"},
                                                         {"usa", "us"},
                                                         {"united states", "us"},
                                                         {"united states of america", "us"},
                                                         {"america", "us"},
                                                         {"south korea", "kr"},
                                                         {"korea", "kr"},
                                                         {"republic of korea", "kr"},
                                                         {"japan", "jp"},
                                                         {"france", "fr"},
                                                         {"germany", "de"},
                                                         {"spain", "es"},
                                                         {"italy", "it"},
                                                         {"canada", "ca"},
                                                         {"australia", "au"},
                                                         {"new zealand", "nz"},
                                                         {"ireland", "ie"},
                                                         {"india", "in"},
                                                         {"china", "cn"},
                                                         {"hong kong", "hk"},
                                                         {"taiwan", "tw"},
                                                         {"thailand", "th"},
                                                         {"sweden", "se"},
                                                         {"norway", "no"},
                                                         {"denmark", "dk"},
                                                         {"finland", "fi"},
                                                         {"netherlands", "nl"},
                                                         {"belgium", "be"},
                                                         {"brazil", "br"},
                                                         {"mexico", "mx"},
                                                         {"turkey", "tr"},
                                                         {"poland", "pl"},
                                                         {"russia", "ru"},
                                                         {"israel", "il"},
                                                         {"south africa", "za"},
                                                         {"argentina", "ar"},
                                                         {"colombia", "co"},
                                                         {"iceland", "is"}};
    return m;
}
inline bool is_code(const std::string& t) {
    for (auto& kv : country_names())
        if (kv.second == t) return true;
    return false;
}
inline const std::map<std::string, std::string>& aliases() {
    static const std::map<std::string, std::string> m = {
        {"nf", "netflix"},     {"nflx", "netflix"},        {"netflix", "netflix"}, {"amz", "amazon"},
        {"amazon", "amazon"},  {"prime", "amazon"},        {"atvp", "apple"},      {"atv", "apple"},
        {"atv+", "apple"},     {"apple", "apple"},         {"appletv", "apple"},   {"dsnp", "disney"},
        {"dsny", "disney"},    {"disney", "disney"},       {"hbo", "hbo"},         {"hmax", "hbo"},
        {"max", "hbo"},        {"hulu", "hulu"},           {"pcok", "peacock"},    {"peacock", "peacock"},
        {"pmtp", "paramount"}, {"paramount", "paramount"}, {"cr", "crunchyroll"},  {"bbc", "bbc"},
        {"itv", "itv"},        {"c4", "channel4"},         {"ch4", "channel4"}};
    return m;
}
inline const prefs::Rx& tag_rx() {
    static prefs::Rx r("^\\s*\\[?([A-Za-z0-9+]{1,10}(?:-[A-Za-z0-9+]{1,10})?)\\]?\\s*(?:[-\\x{2013}|:]\\s+|[|:])", 0);
    return r;
}
inline std::optional<std::string> tag_of(const std::string& name) {
    auto m = tag_rx().match_at(name, 0, true);
    if (!m || (*m)[1].first == std::string::npos) return std::nullopt;
    return name.substr((*m)[1].first, (*m)[1].second - (*m)[1].first);
}
inline std::string strip_ws(std::string s) {
    return py_strip(s);
}

// Where a title is from: the provider's country field, a (GB) in the name, or a UK - tag at its start.
inline std::vector<std::string> countries(const Json& meta) {
    std::vector<std::string> out;
    auto add = [&](const std::string& raw) {
        std::string t = py_lower(py_strip(raw));
        auto it = country_names().find(t);
        if (it != country_names().end())
            t = it->second;
        else
            t = py_strip(raw), t = py_lower(t);
        size_t n = cp_len(t);
        if (!t.empty() && !contains(out, t) && (n == 2 || n <= 30)) out.push_back(t);
    };
    for (const auto& part : split_list(meta.get("country"))) add(part);
    std::string name = py_str(or_(meta.get("name"), Json("")));
    for (size_t i = 0; i + 3 < name.size() + 0; i++) {
        if (name[i] == '(' && i + 3 < name.size() && name[i + 1] >= 'A' && name[i + 1] <= 'Z' && name[i + 2] >= 'A' &&
            name[i + 2] <= 'Z' && name[i + 3] == ')') {
            add(name.substr(i + 1, 2));
            i += 3;
        }
    }
    auto tag = tag_of(name);
    if (tag) {
        std::string l = py_lower(*tag);
        if (is_code(l) || l == "uk") add(*tag);
    }
    if (out.size() > 3) out.resize(3);
    return out;
}
// Which service or group a title comes from, as its name says: "NF - ", "AMZ - ", "Apple TV+ - ".
inline std::vector<std::string> source(const Json& meta) {
    auto tag = tag_of(py_str(or_(meta.get("name"), Json(""))));
    if (!tag) return {};
    std::string t = py_lower(*tag);
    if (is_code(t) || t == "uk") return {};  // that is a country, not a service
    auto it = aliases().find(t);
    return {it != aliases().end() ? it->second : t};
}

using Facets = std::vector<std::pair<std::string, std::vector<std::string>>>;
inline Facets facets(const Json& meta) {
    std::string y = py_strip(py_str(or_(meta.get("year"), Json(""))));
    std::vector<std::string> decade;
    {
        auto m = prefs::Rx("^\\d{4}", 0).match_at(y, 0, true);
        if (m) {
            auto n = py_int(Json(y.substr(0, (*m)[0].second)));
            if (n) decade.push_back(std::to_string(*n / 10 * 10) + "s");
        }
    }
    auto director = split_list(meta.get("director"));
    if (director.size() > 2) director.resize(2);
    auto cast = split_list(meta.get("cast"));
    if (cast.size() > 6) cast.resize(6);
    return {{"genre", split_list(meta.get("genre"))},
            {"director", director},
            {"cast", cast},
            {"decade", decade},
            {"country", countries(meta)},
            {"source", source(meta)}};
}
inline bool has_facets(const Json& meta) {
    return meta.get("genre").truthy() || meta.get("cast").truthy() || meta.get("director").truthy();
}

// How much one remembered title says about your taste, 0..1.
inline double weight(const Json& e) {
    double f = std::max(0.0, std::min(1.0, py_float(or_(e.get("frac"), Json(0))).value()));
    if (f >= 0.85) f = 1.0;
    Json d = or_(e.get("done"), Json::array());
    size_t n = d.is_array() ? d.size() : d.is_string() ? cp_len(d.str()) : 0;
    if (e.get("kind").is_string() && e.get("kind").str() == "series")
        return n ? std::min(1.0, 0.45 + 0.2 * static_cast<double>(n)) : f * 0.8;
    return f;
}

struct Profile {
    double total = 0;
    std::map<std::string, std::map<std::string, double>> p;  // facet -> token -> share
    double share(const std::string& f, const std::string& t) const {
        auto a = p.find(f);
        if (a == p.end()) return 0.0;
        auto b = a->second.find(t);
        return b == a->second.end() ? 0.0 : b->second;
    }
    const std::map<std::string, double>* facet(const std::string& f) const {
        auto a = p.find(f);
        return a == p.end() ? nullptr : &a->second;
    }
};

inline Profile build_profile(const std::vector<Json>& entries, double now) {
    std::map<std::string, std::map<std::string, double>> sums;
    for (auto& kv : FACET_W) sums[kv.first];
    double total = 0;
    for (const auto& e : entries) {
        double w = weight(e);
        if (w < 0.05) continue;
        double at = py_float(or_(e.get("at"), Json(now))).value_or(now);
        w *= std::pow(0.5, std::max(0.0, now - at) / HALF_LIFE);
        total += w;
        for (auto& [f, toks] : facets(e)) {
            std::set<std::string> uniq(toks.begin(), toks.end());
            for (auto& t : uniq) sums[f][t] += w;
        }
    }
    Profile out;
    if (total <= 0) {
        for (auto& kv : FACET_W) out.p[kv.first];
        return out;
    }
    out.total = total;
    for (auto& [f, d] : sums)
        for (auto& [t, v] : d) out.p[f][t] = v / total;
    for (auto& kv : FACET_W) out.p[kv.first];
    return out;
}
// The profile knows something about what you like (a genre, a director or cast), not only how long you watched.
inline bool has_taste(const Profile& prof) {
    for (const char* f : {"genre", "director", "cast", "country"}) {
        auto* d = prof.facet(f);
        if (d && !d->empty()) return true;
    }
    return false;
}

// How well a title fits the profile, and the genre that fits best.
inline std::pair<double, std::string> score_item(const Json& meta, const Profile& prof) {
    double s = 0, best = 0;
    std::string why;
    for (auto& [f, toks] : facets(meta)) {
        double w = 1;
        for (auto& kv : FACET_W)
            if (kv.first == f) w = kv.second;
        double sum = 0;
        for (auto& t : toks) sum += prof.share(f, t);
        s += w * std::min(1.0, sum);
        if (f == "genre")
            for (auto& t : toks)
                if (prof.share(f, t) > best) {
                    best = prof.share(f, t);
                    why = t;
                }
    }
    if (auto r = py_float(or_(meta.get("rating"), Json(0)))) s += 0.25 * std::min(10.0, std::max(0.0, *r)) / 10.0;
    auto* mine = prof.facet("country");
    auto theirs = countries(meta);
    if (mine && !mine->empty() && !theirs.empty()) {
        bool any = false;
        for (auto& c : theirs)
            if (prof.share("country", c)) any = true;
        if (!any) s -= FOREIGN;  // from somewhere you do not watch
    }
    return {s, why.empty() ? "" : py_title(why)};
}

// The best `limit` of `pool` for this profile, and the films whose genre and cast are not known yet (best guesses first) so they
// can be looked up.
inline std::pair<std::vector<Json>, std::vector<Json>> rank(const std::vector<Json>& pool, const Profile& prof,
                                                            const std::set<std::pair<std::string, std::string>>& seen,
                                                            const std::function<Json(const Json&)>& meta_of, int limit = 80,
                                                            double min_rating = 0.0, const std::string& rating_field = "rating") {
    struct Sc {
        double s;
        size_t i;
        const Json* r;
        std::string why;
    };
    std::vector<Sc> scored;
    std::vector<Sc> unknown;
    std::set<std::string> done;
    for (size_t i = 0; i < pool.size(); i++) {
        const Json& r = pool[i];
        std::string kind = r.get("kind").is_string() ? r.get("kind").str() : "", id = py_str(r.get("id"));
        bool kind_is_str = r.get("kind").is_string();
        if (kind_is_str && seen.count({kind, id})) continue;
        std::string key = r.get("kind").dump(true) + "\x01" + id;
        if (done.count(key)) continue;
        done.insert(key);
        Json meta = meta_of(r);
        auto [s, why] = score_item(meta, prof);
        scored.push_back({s, i, &r, why});
        if (!has_facets(meta)) unknown.push_back({s, i, &r, ""});
    }
    auto cmp = [](const Sc& a, const Sc& b) { return a.s != b.s ? a.s > b.s : a.i < b.i; };
    std::stable_sort(scored.begin(), scored.end(), cmp);
    if (min_rating > 0) {  // only what the provider rates at or above this (one it does not rate stays)
        auto fine = [&](const Json& r) {
            double v = py_float(or_(r.get(rating_field), Json(0))).value_or(0.0);
            return v <= 0 || v >= min_rating;
        };
        std::vector<Sc> good;
        for (auto& t : scored)
            if (fine(*t.r)) good.push_back(t);
        if (good.size() >= 12) scored = good;  // unless that leaves too little to choose from
    }
    std::vector<Json> rows;
    for (size_t k = 0; k < scored.size() && static_cast<int>(k) < limit; k++) {
        Json row = *scored[k].r;
        if (!scored[k].why.empty()) {
            std::string sub = py_str(or_(scored[k].r->get("sub"), Json(""))) + "  \xC2\xB7  " + scored[k].why;
            // .strip(" ·")
            auto v = to_cps(sub);
            size_t a = 0, b = v.size();
            while (a < b && (v[a] == U' ' || v[a] == 0xB7)) a++;
            while (b > a && (v[b - 1] == U' ' || v[b - 1] == 0xB7)) b--;
            row.set("sub", Json(from_cps(v, a, b)));
        }
        rows.push_back(row);
    }
    std::stable_sort(unknown.begin(), unknown.end(), cmp);
    std::vector<Json> unk;
    for (auto& t : unknown) unk.push_back(*t.r);
    return {rows, unk};
}

// The titles you have watched, newest first, and how far you got.
class Taste {
public:
    static constexpr size_t MAX = 300;
    std::vector<Json> entries;
    std::function<bool()> allowed = [] { return true; };
    std::function<double()> wall = [] { return static_cast<double>(std::time(nullptr)); };
    std::function<double()> mono = [] {
        return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    };

    Taste(Settings& settings, std::string key) : s_(settings), key_(std::move(key)) { load(); }
    void load() {
        entries.clear();
        auto raw = Json::parse(s_.get(key_, ""));
        Json r = raw ? *raw : Json::array();
        if (s_.get(key_, "").empty()) r = Json::array();
        if (!r.is_array()) return;
        for (const auto& e : r.items()) {
            Json k = e.is_object() ? e.get("kind") : Json();
            if (e.is_object() && e.get("id").truthy() && k.is_string() && (k.str() == "movie" || k.str() == "series"))
                entries.push_back(e);
        }
    }
    void save() {
        Json a = Json::array();
        for (size_t i = 0; i < entries.size() && i < MAX; i++) a.push(entries[i]);
        s_.set(key_, a.dump());
        saved_at_ = mono();
    }
    // Note that `ident` is being watched, `frac` of the way (0..1). `ep` names the episode of a series. Returns false when
    // nothing is being kept.
    bool record(const std::string& kind, const Json& ident, const Json& meta, double frac, const std::string& ep = "",
                const std::string& cat = "", std::optional<double> now_in = std::nullopt, bool force = false) {
        if (!allowed() || !ident.truthy()) return false;
        double now = now_in ? *now_in : wall();
        frac = std::max(0.0, std::min(1.0, frac));
        std::string id = py_str(ident);
        int at = -1;
        for (size_t i = 0; i < entries.size(); i++)
            if (entries[i].get("kind").str() == kind && py_str(entries[i].get("id")) == id) {
                at = static_cast<int>(i);
                break;
            }
        bool is_new = at < 0;
        Json e;
        if (is_new) {
            e = Json::object();
            e.set("kind", Json(kind));
            e.set("id", Json(id));
            e.set("frac", Json(0.0));
            e.set("done", Json::array());
        } else {
            e = entries[at];
            entries.erase(entries.begin() + at);
        }
        double old = py_float(or_(e.get("frac"), Json(0))).value();
        double rounded = std::strtod(fmt_printf("%.3f", frac).c_str(), nullptr);
        e.set("frac", Json(std::max(old, rounded)));
        Json done = e.get("done");
        bool has_ep = false;
        if (done.is_array())
            for (const auto& d : done.items())
                if (d.is_string() && d.str() == ep) has_ep = true;
        if (!ep.empty() && frac >= 0.6 && !has_ep) {
            Json nd = Json::array();
            const Json dd = done;
            std::vector<Json> all;
            for (const auto& d : dd.items()) all.push_back(d);
            all.push_back(Json(ep));
            for (size_t i = all.size() > 40 ? all.size() - 40 : 0; i < all.size(); i++) nd.push(all[i]);
            e.set("done", nd);
        }
        std::vector<std::string> ks = KEEP;
        ks.push_back("name");
        for (auto& k : ks) {
            std::string v = py_strip(py_str(or_(meta.get(k), Json(""))));
            if (!v.empty() && !e.get(k).truthy()) e.set(k, Json(cp_prefix(v, 200)));
        }
        if (!cat.empty()) e.set("cat", Json(cat));
        e.set("at", Json(now));
        entries.insert(entries.begin(), e);
        if (entries.size() > MAX) entries.resize(MAX);
        if (is_new || force || mono() - saved_at_ >= SAVE_EVERY) save();
        return true;
    }
    // Forget the last `seconds` of viewing (0 = all of it).
    int clear(long long seconds = 0, std::optional<double> now_in = std::nullopt) {
        double now = now_in ? *now_in : wall();
        int before = static_cast<int>(entries.size());
        if (seconds <= 0)
            entries.clear();
        else {
            double cut = now - static_cast<double>(seconds);
            std::vector<Json> keep;
            for (auto& e : entries)
                if (py_float(or_(e.get("at"), Json(0))).value() < cut) keep.push_back(e);
            entries = keep;
        }
        int gone = before - static_cast<int>(entries.size());
        if (gone) save();
        return gone;
    }
    // Fill in genre and the rest from `lookup`(kind, id) for titles that were watched before the provider had been asked.
    int fill_meta(const std::function<Json(const std::string&, const Json&)>& lookup) {
        int n = 0;
        for (auto& e : entries) {
            if (has_facets(e)) continue;
            Json got = or_(lookup(e.get("kind").str(), e.get("id")), Json::object());
            bool any = false;
            for (auto& k : KEEP)
                if (got.get(k).truthy()) any = true;
            if (!any) continue;
            for (auto& k : KEEP)
                if (got.get(k).truthy() && !e.get(k).truthy()) e.set(k, Json(cp_prefix(py_str(got.get(k)), 200)));
            n++;
        }
        if (n) save();
        return n;
    }
    std::vector<std::pair<std::string, std::string>> missing_meta() const {
        std::vector<std::pair<std::string, std::string>> out;
        for (auto& e : entries)
            if (!has_facets(e) && weight(e) >= 0.1) out.push_back({e.get("kind").str(), py_str(e.get("id"))});
        return out;
    }
    std::set<std::pair<std::string, std::string>> seen() const {
        std::set<std::pair<std::string, std::string>> out;
        for (auto& e : entries)
            if (weight(e) >= MIN_WEIGHT) out.insert({e.get("kind").str(), py_str(e.get("id"))});
        return out;
    }
    bool ready() const { return static_cast<int>(seen().size()) >= MIN_TITLES; }
    // The provider categories you watch most from, best first.
    std::vector<std::string> top_cats(const std::string& kind, int n = 4) const {
        std::vector<std::pair<std::string, double>> tally;
        for (auto& e : entries) {
            if (e.get("kind").str() == kind && e.get("cat").truthy()) {
                std::string c = py_str(e.get("cat"));
                bool found = false;
                for (auto& t : tally)
                    if (t.first == c) {
                        t.second += weight(e);
                        found = true;
                    }
                if (!found) tally.push_back({c, 0.0 + weight(e)});
            }
        }
        std::stable_sort(tally.begin(), tally.end(), [](auto& a, auto& b) { return a.second > b.second; });
        std::vector<std::string> out;
        for (size_t i = 0; i < tally.size() && static_cast<int>(i) < n; i++) out.push_back(tally[i].first);
        return out;
    }
    // Your taste, from films only or shows only when `kind` is given.
    Profile profile(std::optional<double> now_in = std::nullopt, const std::string& kind = "") const {
        std::vector<Json> use;
        for (auto& e : entries)
            if (kind.empty() || e.get("kind").str() == kind) use.push_back(e);
        return build_profile(use, now_in ? *now_in : wall());
    }

private:
    Settings& s_;
    std::string key_;
    double saved_at_ = 0;
};

// Genre, cast, director, year and rating per title, kept on disk so a title is only ever asked about once.
class MetaCache {
public:
    static constexpr size_t MAX = 6000;
    explicit MetaCache(const std::string& path = "") : path_(path) {
        if (path_.empty()) return;
        std::ifstream f(path_, std::ios::binary);
        if (!f) return;
        std::stringstream ss;
        ss << f.rdbuf();
        auto raw = Json::parse(ss.str());
        if (!raw || !raw->is_object()) return;
        const Json o = *raw;
        for (const auto& kv : o.members())
            if (kv.second.is_object()) insert(kv.first, kv.second);
    }
    static std::string key(const std::string& pid, const std::string& kind, const Json& ident) {
        return pid + ":" + kind + ":" + py_str(ident);
    }
    bool has(const std::string& k) {
        std::lock_guard<std::mutex> g(m_);
        return idx_.count(k) > 0;
    }
    Json get(const std::string& k) {
        std::lock_guard<std::mutex> g(m_);
        auto it = idx_.find(k);
        return it == idx_.end() ? Json::object() : it->second->second;
    }
    void put(const std::string& k, const Json& meta) {
        Json clean = Json::object();
        for (auto& f : KEEP)
            if (meta.get(f).truthy()) clean.set(f, Json(cp_prefix(py_str(meta.get(f)), 200)));
        std::lock_guard<std::mutex> g(m_);
        erase(k);
        insert(k, clean);
        while (data_.size() > MAX) erase(data_.front().first);
    }
    void save() {
        if (path_.empty()) return;
        std::string text;
        {
            std::lock_guard<std::mutex> g(m_);
            Json o = Json::object();
            for (auto& kv : data_) o.set(kv.first, kv.second);
            text = o.dump();
        }
        try {
            std::filesystem::path p(path_);
            std::filesystem::create_directories(p.parent_path());
            std::string tmp = path_ + ".tmp";
            {
                std::ofstream f(tmp, std::ios::binary);
                f << text;
            }
            std::filesystem::rename(tmp, p);
        } catch (...) {
        }
    }
    std::vector<std::pair<std::string, Json>> items() {
        std::lock_guard<std::mutex> g(m_);
        return {data_.begin(), data_.end()};
    }

private:
    std::string path_;
    std::mutex m_;
    std::list<std::pair<std::string, Json>> data_;
    std::unordered_map<std::string, std::list<std::pair<std::string, Json>>::iterator> idx_;
    void insert(const std::string& k, const Json& v) {
        data_.push_back({k, v});
        idx_[k] = std::prev(data_.end());
    }
    void erase(const std::string& k) {
        auto it = idx_.find(k);
        if (it == idx_.end()) return;
        data_.erase(it->second);
        idx_.erase(it);
    }
};

// Looks titles up one at a time, with a pause between, in a thread of its own, so a provider that is slow (or that counts
// requests) is never hammered.
class MetaFetcher {
public:
    std::function<Json(const Json&)> fetch;  // may throw: the provider said no
    std::function<std::string(const Json&)> key_of;
    std::function<void(int)> on_idle = [](int) {};
    double delay = 0.6;
    MetaFetcher(std::function<Json(const Json&)> f, MetaCache& cache, std::function<std::string(const Json&)> k)
        : fetch(std::move(f)), key_of(std::move(k)), cache_(cache) {}
    ~MetaFetcher() { stop_all(); }

    // Queue the first `limit` items not already known. Returns how many were added.
    int submit(const std::vector<Json>& items, int limit = 40) {
        int added = 0;
        std::lock_guard<std::mutex> g(m_);
        for (const auto& it : items) {
            if (added >= limit) break;
            std::string k = key_of(it);
            if (queued_.count(k) || failed_.count(k) || cache_.has(k)) continue;
            queue_.push_back(it);
            queued_.insert(k);
            added++;
        }
        if (added && !running_ && !stopped_) {
            running_ = true;
            active_++;
            std::thread([this] { run(); }).detach();
        }
        return added;
    }
    int pending() {
        std::lock_guard<std::mutex> g(m_);
        return static_cast<int>(queue_.size());
    }
    void stop() {
        std::lock_guard<std::mutex> g(m_);
        queue_.clear();
        queued_.clear();
    }  // drop what is waiting (the playlist changed)
    void wait() {
        std::unique_lock<std::mutex> g(m_);
        cv_.wait(g, [this] { return active_ == 0; });
    }  // for tests
    bool failed(const std::string& k) {
        std::lock_guard<std::mutex> g(m_);
        return failed_.count(k) > 0;
    }
    void stop_all() {
        {
            std::lock_guard<std::mutex> g(m_);
            stopped_ = true;
            queue_.clear();
        }
        wait();
    }

private:
    MetaCache& cache_;
    std::mutex m_;
    std::condition_variable cv_;
    std::vector<Json> queue_;
    std::set<std::string> queued_, failed_;
    int active_ = 0;
    bool running_ = false, stopped_ = false;
    void run() {
        int n = 0;
        while (true) {
            Json it;
            {
                std::lock_guard<std::mutex> g(m_);
                if (queue_.empty() || stopped_) {
                    running_ = false;
                    break;
                }
                it = queue_.front();
                queue_.erase(queue_.begin());
            }
            std::string k = key_of(it);
            try {
                cache_.put(k, or_(fetch(it), Json::object()));
                n++;
            } catch (...) {
                std::lock_guard<std::mutex> g(m_);
                failed_.insert(k);
            }  // the provider said no: not again today
            {
                std::lock_guard<std::mutex> g(m_);
                queued_.erase(k);
            }
            if (delay > 0) std::this_thread::sleep_for(std::chrono::duration<double>(delay));
        }
        if (n) {
            cache_.save();
            try {
                on_idle(n);
            } catch (...) {
            }
        }
        std::lock_guard<std::mutex> g(m_);
        active_--;
        cv_.notify_all();
    }
};

}  // namespace rec
}  // namespace arm
