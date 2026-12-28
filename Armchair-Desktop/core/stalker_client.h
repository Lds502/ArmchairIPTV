// The Stalker / Ministra portal client (dopeiptv providers/stalker.py StalkerClient): the handshake and token, paged lists, the
// links kept for a few seconds, what plays a title across sessions, the archive (catch-up) by programme and the portal's own
// guide. The rows and the pure helpers are in stalker_logic.h; this file is the calls around them. It speaks to the network only
// through HttpTransport::send.
#pragma once
#include <atomic>
#include <chrono>
#include <cmath>
#include <map>
#include <tuple>
#include <mutex>
#include "box_clients.h"
#include "stalker_logic.h"

namespace arm {

class StalkerClient : public ListCache, public Client {
public:
    static constexpr const char* USER_AGENT =
        "Mozilla/5.0 (QtEmbedded; U; Linux; C) AppleWebKit/533.3 (KHTML, like Gecko) MAG200 stbapp ver: 2 rev: 250 Safari/533.3";
    static constexpr const char* X_USER_AGENT = "Model: MAG250; Link: WiFi";
    static constexpr const char* FIRMWARE =
        "ImageDescription: 0.2.18-r23-250; ImageDate: Fri Jan 15 15:20:44 EET 2016; PORTAL version: 5.6.1; API Version: JS API version: 343; STB API version: 146; Player Engine version: 0x58c";
    static constexpr double NET_COOLDOWN_SECS = 30;
    static constexpr double LINK_BUDGET_SECS = 8.0;
    static constexpr double LINK_CACHE_SECS = 30.0;
    static constexpr double LINK_FAIL_SECS = 5.0;
    static constexpr double ARCHIVE_BUDGET_SECS = 15.0;
    static constexpr double ARCHIVE_TODAY_SECS = 300.0;
    static constexpr double ARCHIVE_PAST_SECS = 1800.0;
    static constexpr int ARCHIVE_TABLE_DAYS = 7;
    static constexpr int MAX_PAGES = 200;
    static constexpr int EPG_PAGES = 10;
    static constexpr int SEASON_PAGES = 20;
    static constexpr size_t KNOWN_MAX = 3000;
    // The window fetches this client's play addresses off its thread first, and plays a portal's archive by programme
    // (archive_link).
    static constexpr bool slow_links = true;
    static constexpr bool archive_by_programme = true;

    std::string mac;
    std::string username, password;  // there is no account name or password, only the MAC
    std::string epg_url;             // a portal rarely serves XMLTV: empty tells the guide there is none to fetch
    std::optional<long long> max_connections;
    Tr tr = [](const std::string& k, const std::map<std::string, std::string>&) { return k; };

    StalkerClient(const std::string& srv, const std::string& mac_in, HttpTransport& http,
                  std::optional<std::string> cache_path = std::nullopt)
        : ListCache(std::move(cache_path)), http_(http) {
        std::string s = py_strip(srv);
        if (!s.empty() && s.find("://") == std::string::npos) s = "http://" + s;
        server = rstrip_chars(s, '/');
        mac = normalize_mac(mac_in);
        http_.apply_session(USER_AGENT, {{"X-User-Agent", X_USER_AGENT}}, "");
        log_name = "stalker";
        endpoints_ = portal_endpoints(server);
    }

    // ---- the Client interface ------------------------------------------------------------------------------------------------
    std::string server_address() const override { return server; }
    void clear_list_cache() override { ListCache::clear_list_cache(); }
    void refetch_after(double when) override { set_refetch_after(when); }
    std::string xmltv() override { return ""; }
    std::vector<std::string> timeshift_urls(const Json&, const NaiveTime&, long long) override { return {}; }

    // The portal's login (handshake and profile), answered like XtreamClient::authenticate.
    Json authenticate() override {
        logged_in(std::nullopt);
        Json o = Json::object();
        o.set("user_info", user_info(Json::object()));
        o.set("server_info", server_info());
        return o;
    }
    // The account as XtreamClient::account_info has it; {} on any error rather than raising.
    Json account_info() override {
        try {
            logged_in(std::nullopt);
        } catch (const std::exception& e) {
            log("warning", "stalker account_info @ " + server + " failed: " + redact(e.what()));
            return Json::object();
        }
        Json main;
        try {
            main = call({{"type", "account_info"}, {"action", "get_main_info"}});
        } catch (const std::exception& e) {
            log("info", "stalker get_main_info @ " + server + ": nothing - " + redact(e.what()));
        }
        if (!main.is_object()) main = Json::object();
        long long maxc = st_int(main.get("max_connections"));
        if (maxc > 0) set_max_connections(maxc);
        Json o = Json::object();
        o.set("user_info", user_info(main));
        o.set("server_info", server_info());
        return o;
    }

    // ---- lists ---------------------------------------------------------------------------------------------------------------
    Json live_categories() override {
        return cached_list({Json("itv_genres")}, [&](Reply&) { return categories("itv", "get_genres"); });
    }
    Json live_streams(const Json& category) override {
        Json rows = cached_list({Json("itv_all")}, [&](Reply&) { return all_channels(); });
        if (rows.truthy()) {
            if (category.is_null()) return rows;
            std::string want = py_str(category);
            Json out = Json::array();
            for (const auto& r : rows.items())
                if (r.is_object() && r.get("category_id").is_string() && r.get("category_id").str() == want) out.push(r);
            return out;
        }
        // no get_all_channels on this portal: the genre's pages instead
        std::string genre = category.is_null() ? "*" : py_str(category);
        return cached_list({Json("itv_genre"), Json(genre)}, [&](Reply&) {
            return rows_json(live_rows(rows_json(
                pages({{"type", "itv"}, {"action", "get_ordered_list"}, {"genre", genre}, {"fav", "0"}, {"sortby", "number"}}))));
        });
    }
    Json vod_categories() override {
        return cached_list({Json("vod_categories")}, [&](Reply&) { return categories("vod", "get_categories"); });
    }
    Json vod_streams(const Json& category) override {
        Json out = Json::array();
        const Json all = titles("vod", category);
        for (const auto& r : all.items())
            if (r.has("stream_id")) out.push(r);
        return out;
    }
    Json series_categories() override {
        if (series_module() == "series")
            return cached_list({Json("series_categories")}, [&](Reply&) { return categories("series", "get_categories"); });
        return vod_categories();
    }
    Json series_list(const Json& category) override {
        Json out = Json::array();
        const Json all = titles(series_module(), category);
        for (const auto& r : all.items())
            if (r.has("series_id")) out.push(r);
        return out;
    }

    // A film's details as get_vod_info has them, from its row in a list fetched before; {} when no list holds it.
    Json vod_info(const Json& vod_id) override {
        Json row = find({"vod"}, "stream_id", vod_id);
        if (row.is_null()) return Json::object();
        Json info = row.get("_info").truthy() ? row.get("_info") : Json::object();
        if (!info.is_object()) throw std::runtime_error("TypeError");
        info.set("name", need(row, "name"));
        info.set("movie_image", need(row, "stream_icon"));
        info.set("cover_big", need(row, "stream_icon"));
        info.set("rating", need(row, "rating"));
        Json data = Json::object();
        for (const char* k : {"stream_id", "name", "added", "category_id", "container_extension", "custom_sid", "direct_source"})
            data.set(k, need(row, k));
        Json o = Json::object();
        o.set("info", info);
        o.set("movie_data", data);
        return o;
    }
    // Seasons and episodes as get_series_info has them; a step the portal does not offer gives nothing rather than an error.
    Json series_info(const Json& series_id) override {
        std::string sid = py_str(series_id);
        Json show = find({"vod", "series"}, "series_id", series_id);
        if (show.is_null()) show = Json::object();
        std::string module = series_module();
        Json known;
        Json out = st_series_info(
            root_(), module, sid, show, [&](const std::string& season_id) { return drill(module, sid, season_id); }, known);
        if (known.is_object() && known.size() > 0) remember(known);
        return out;
    }

    // ---- playback ------------------------------------------------------------------------------------------------------------
    // Whether method(ident) answers at once: its link is kept, or the portal just gave none.
    bool link_ready(const std::string& method, const Json& ident) {
        std::string prefix = method == "live_url" ? "l" : method == "vod_url" ? "v" : method == "episode_url" ? "e" : "";
        if (prefix.empty()) return true;
        std::string key = prefix + py_str(ident);
        return !cached_link(key).empty() || failed_lately(key);
    }
    // A channel's link is not to be served again: a portal's play token is often good once.
    void forget_link(const Json& stream_id) {
        std::lock_guard<std::mutex> g(link_lock_);
        links_.erase("l" + py_str(stream_id));
        failed_.erase("l" + py_str(stream_id));
    }
    std::string live_url(const Json& stream_id, const std::string& = "") override {
        Json row = find({"itv_all", "itv_genre"}, "stream_id", stream_id);
        if (row.is_null() && disk_hit({Json("itv_all")}, std::nullopt))
            row = find({"itv_all"}, "stream_id", stream_id);  // a favourite played before the lineup loaded
        return link("l" + py_str(stream_id), "itv", cmd_of(row));
    }
    std::string vod_url(const Json& stream_id, const Json& = Json()) override {
        std::string key = "v" + py_str(stream_id);
        std::string hit = cached_link(key);
        if (!hit.empty()) return hit;
        Json row = find({"vod"}, "stream_id", stream_id);
        std::string cmd = cmd_of(row);
        if (!cmd.empty()) {
            Json e = Json::object(), c = Json::object();
            c.set("cmd", cmd);
            e.set(key, c);
            remember(e);
        } else {
            // a film resumed from an earlier session, or else the name Ministra gives a film by its id
            cmd = py_str(or_(known_get(key).get("cmd"), Json("")));
            if (cmd.empty()) cmd = "/media/" + py_str(stream_id) + ".mpg";
        }
        return link(key, "vod", cmd);
    }
    std::string episode_url(const Json& episode_id, const Json& = Json()) override {
        std::string key = "e" + py_str(episode_id);
        std::string hit = cached_link(key);
        if (!hit.empty()) return hit;
        Json rec = known_get(key);
        double deadline = mono() + LINK_BUDGET_SECS;
        std::string cmd = py_str(or_(rec.get("cmd"), Json("")));
        if (cmd.empty() && rec.get("episode_id").truthy()) cmd = episode_file(rec, deadline);
        return link(key, "vod", cmd, py_str(or_(rec.get("series"), Json(""))), deadline);
    }

    // ---- programme guide -----------------------------------------------------------------------------------------------------
    Json short_epg(const Json& stream_id, int limit) override {
        Json js =
            call({{"type", "itv"}, {"action", "get_short_epg"}, {"ch_id", py_str(stream_id)}, {"size", std::to_string(limit)}});
        return programmes(data_of(js), stream_id);
    }
    // Today's programme table (get_simple_data_table, page by page), or short_epg's answer where the portal has no table.
    Json epg_table(const Json& stream_id) override {
        Json got = programmes(rows_json(table_rows(stream_id, day_of(wall()))), stream_id);
        return got.truthy() ? got : short_epg(stream_id, 24);
    }

    // ---- archive (catch-up) --------------------------------------------------------------------------------------------------
    // The programme in the portal's guide to play from *start*: {"start", "stop", "row"}, or null when the guide has none then.
    Json archive_programme(const Json& stream_id, double start, std::optional<double> stop = std::nullopt) {
        std::string today = day_of(wall());
        for (const auto& day : days_around(start)) {
            if (day > today) break;
            Json found = pick_programme(archive_rows(day_rows(stream_id, day)), start, stop);
            if (!found.is_null()) return found;
        }
        return Json();
    }
    // A channel's archive from *start* (unix time): {"url","start","stop","offset","title","id"}, or null when the portal has no
    // such programme or no address for it. A network failure raises: it says nothing about the archive.
    Json archive_link(const Json& stream_id, double start, std::optional<double> stop = std::nullopt) {
        Json prog;
        try {
            prog = archive_programme(stream_id, start, stop);
        } catch (const LocalizedError& e) {
            log("warning", std::string("stalker tv_archive @ ") + server + ": no guide - " + e.what());
            return Json();
        }
        if (prog.is_null()) {
            log("info", "stalker tv_archive @ " + server + ": no programme in the guide");
            return Json();
        }
        Json row = prog.get("row");
        std::string pid = st_text(row.get("id"));
        std::string url = archive_create_link(archive_cmds(row));
        if (url.empty()) return Json();
        Json o = Json::object();
        o.set("url", url);
        o.set("start", prog.get("start"));
        o.set("stop", prog.get("stop"));
        o.set("offset", std::max(0.0, start - prog.get("start").number()));
        o.set("title", st_text(row.get("name")));
        o.set("id", pid);
        return o;
    }
    // The channel's programmes of the last *days* days and today, as epg_table has them, for the archive's list.
    Json archive_table(const Json& stream_id, long long days_in) {
        long long days = std::max(0LL, std::min(days_in, static_cast<long long>(ARCHIVE_TABLE_DAYS)));
        long long today = day_number(wall());
        std::vector<Json> rows;
        for (long long d = 0; d <= days; d++) {
            std::string day = day_string(today - d);
            try {
                for (auto& r : day_rows(stream_id, day)) rows.push_back(r);
            } catch (const std::exception& e) {
                if (d == 0) throw;
                log("info", "stalker archive list @ " + server + ": stopped at " + day + " - " + redact(e.what()));
                break;
            }
        }
        bool any = false;
        for (const auto& r : rows)
            if (st_flag(r.get("mark_archive"))) {
                any = true;
                break;
            }
        if (any) {
            std::vector<Json> keep;
            for (const auto& r : rows)
                if (!r.has("mark_archive") || st_flag(r.get("mark_archive"))) keep.push_back(r);
            rows = keep;
        }
        Json got = programmes(rows_json(rows), stream_id);
        return got.truthy() ? got : epg_table(stream_id);
    }

private:
    HttpTransport& http_;
    std::vector<std::string> endpoints_;
    std::mutex state_mx_;  // endpoint_, profile_, auth_
    std::optional<std::string> endpoint_;
    std::optional<std::pair<std::string, std::string>> auth_;  // (endpoint, token)
    Json profile_ = Json::object();
    std::timed_mutex auth_lock_;
    std::atomic<double> net_down_until_{0.0};
    std::mutex link_lock_;
    std::map<std::string, std::pair<double, std::string>> links_;
    std::map<std::string, double> failed_;
    std::map<std::pair<std::string, std::string>, std::pair<double, std::vector<Json>>> days_;
    std::mutex known_lock_;
    bool known_loaded_ = false;
    std::vector<std::pair<std::string, Json>> known_;  // newest last

    struct Timeouts {
        double connect, read;
    };

    static Json need(const Json& row, const char* k) {
        if (!row.has(k)) throw std::runtime_error(std::string("KeyError: ") + k);
        return row.get(k);
    }
    static Json rows_json(const std::vector<Json>& v) {
        Json a = Json::array();
        for (const auto& r : v) a.push(r);
        return a;
    }
    static Json data_of(const Json& js) { return js.is_object() ? js.get("data") : js; }
    static std::string cmd_of(const Json& row) { return row.is_object() ? py_str(or_(row.get("_cmd"), Json(""))) : ""; }
    PortalRoot root_() { return PortalRoot{root()}; }
    void set_max_connections(long long n) {
        std::lock_guard<std::mutex> g(state_mx_);
        max_connections = n;
    }

    // ---- state ---------------------------------------------------------------------------------------------------------------
    std::optional<std::pair<std::string, std::string>> auth_now() {
        std::lock_guard<std::mutex> g(state_mx_);
        return auth_;
    }
    std::string endpoint_or(const std::string& d) {
        std::lock_guard<std::mutex> g(state_mx_);
        return endpoint_ ? *endpoint_ : d;
    }
    Json profile() {
        std::lock_guard<std::mutex> g(state_mx_);
        return profile_;
    }

    // The MAC and the token out of a line before it is logged.
    std::string redact(std::string text) {
        auto a = auth_now();
        for (const std::string& secret : {mac, lower_ascii(mac), url_quote(mac, ""), a ? a->second : std::string()})
            if (!secret.empty() && cp_len(secret) > 3) text = replace_all(text, secret, "***");
        return text;
    }

    // ---- requests ------------------------------------------------------------------------------------------------------------
    Params headers(const std::string& endpoint, const std::string& token) const {
        Params h = {{"Referer", api_base(endpoint) + "/c/"}, {"Cookie", "mac=" + mac + "; stb_lang=en; timezone=UTC"}};
        if (!token.empty()) h.push_back({"Authorization", "Bearer " + token});
        return h;
    }
    Timeouts timeout(double read, std::optional<double> deadline) {
        if (!deadline) return {10.0, read};
        double left = *deadline - mono();
        if (left < 0.5) throw NetError("Timeout", "no time left for this link");
        return {std::min(5.0, left), std::min(read, left)};
    }
    static bool not_offered(const NetError& e) {
        return e.kind == "HTTPError" && (e.status == 400 || e.status == 404 || e.status == 405 || e.status == 501);
    }

    static bool auth_failed_text(const std::string& text) {
        std::vector<char32_t> cps = to_cps(text);
        if (cps.size() > 300) cps.resize(300);
        std::string s;  // ASCII letters lower-cased, anything else kept apart as '\x01'
        for (char32_t c : cps) s += (c < 0x80) ? static_cast<char>(std::tolower(static_cast<int>(c))) : '\x01';
        std::vector<bool> ws;
        for (char32_t c : cps) ws.push_back(is_space_cp(c));
        auto at = [&](size_t i, const char* lit) {
            size_t n = std::strlen(lit);
            return i + n <= s.size() && s.compare(i, n, lit) == 0;
        };
        for (size_t i = 0; i < s.size(); i++) {
            size_t p = i;
            if (at(i, "un")) {
                size_t q = i + 2;
                if (at(q, "authori") && q + 7 < s.size() && (s[q + 7] == 's' || s[q + 7] == 'z') && at(q + 8, "ed")) return true;
            }
            if (at(p, "authori") && p + 7 < s.size() && (s[p + 7] == 's' || s[p + 7] == 'z') && at(p + 8, "ation")) {
                size_t q = p + 13, w = q;
                while (w < s.size() && ws[w]) w++;
                if (w > q && at(w, "failed")) return true;
            }
        }
        return false;
    }

    // GET one call: (the parsed reply, whether the portal refused the token). A network failure starts the fail-fast cooldown;
    // any other HTTP error raises.
    std::pair<Json, bool> request(const std::string& endpoint, const Params& params, const std::string& token, Timeouts to) {
        auto get_param = [&](const char* k) {
            for (const auto& kv : params)
                if (kv.first == k) return kv.second;
            return std::string("None");
        };
        std::string what = get_param("type") + "/" + get_param("action");
        double t0 = mono();
        if (t0 < net_down_until_.load()) {
            char b[32];
            std::snprintf(b, sizeof b, "%.0f", net_down_until_.load() - t0);
            throw NetError("ConnectionError", tr("err_provider_cooldown", {{"secs", b}}));
        }
        HttpRequest rq;
        rq.method = "GET";
        rq.url = endpoint;
        rq.params = params;
        rq.params.push_back({"JsHttpRequest", "1-xml"});
        rq.headers = headers(endpoint, token);
        rq.connect_timeout = to.connect;
        rq.read_timeout = to.read;
        HttpResponse r;
        try {
            r = http_.send(rq);
        } catch (const NetError& e) {
            if (e.down()) {
                net_down_until_ = mono() + NET_COOLDOWN_SECS;
                log("warning", "stalker " + what + " @ " + server + ": request failed - " + e.kind + ": " + redact(e.what()) +
                                   " (failing fast)");
            } else
                log("warning", "stalker " + what + " @ " + server + ": request failed - " + e.kind + ": " + redact(e.what()));
            throw;
        }
        net_down_until_ = 0.0;
        if (r.status == 401 || r.status == 403) {
            log("info", "stalker " + what + " @ " + server + ": HTTP " + std::to_string(r.status));
            return {Json(), true};
        }
        if (r.status != 200) {
            log("warning", "stalker " + what + " @ " + server + ": HTTP " + std::to_string(r.status));
            if (r.status >= 400 && r.status < 600) throw NetError("HTTPError", std::to_string(r.status) + " Error", r.status);
        }
        auto parsed = reply_json(r);
        if (!parsed) {
            // Ministra answers an expired token with a bare text line.
            std::string text = r.encoding.empty() ? utf8_lossy(r.body) : decode_charset(r.body, r.encoding);
            if (auth_failed_text(text)) return {Json(), true};
            log("warning", "stalker " + what + " @ " + server + ": non-JSON reply");
            throw ParseError("ValueError");
        }
        const Json& data = *parsed;
        if (data.is_object() && !data.has("js")) {
            Json said = or_(or_(data.get("text"), data.get("error")), Json(""));
            if (auth_failed_text(py_str(said))) return {Json(), true};
        }
        return {data, false};
    }

    // One portal call, logged in first: the reply's js. A refused token is renewed (tokens expire) and the call made once more.
    Json call(const Params& params, double read = 20.0, std::optional<double> deadline = std::nullopt) {
        auto [endpoint, token] = logged_in(deadline);
        for (int again = 0; again < 2; again++) {
            auto [data, refused] = request(endpoint, params, token, timeout(read, deadline));
            if (!refused) return data.is_object() ? data.get("js") : Json();
            if (again) break;
            log("info", "stalker @ " + server + ": the token was refused - handshaking again");
            std::tie(endpoint, token) = logged_in(deadline, token);
        }
        log("warning", "stalker @ " + server + ": refused after a new handshake");
        throw LocalizedError("err_wrong_login");
    }

    // (endpoint, token): logged in first when there is no token yet, or when it is *stale* - unless another thread renewed it
    // already.
    std::pair<std::string, std::string> logged_in(std::optional<double> deadline, const std::string& stale = "") {
        auto a = auth_now();
        if (a && a->second != stale) return *a;
        if (deadline) {
            double wait = std::max(0.0, *deadline - mono());
            if (!auth_lock_.try_lock_for(std::chrono::duration<double>(wait)))
                throw NetError("Timeout", "still logging in to the portal");
        } else
            auth_lock_.lock();
        struct Unlock {
            std::timed_mutex& m;
            ~Unlock() { m.unlock(); }
        } unlock{auth_lock_};
        a = auth_now();
        if (!a || a->second == stale) {
            {
                std::lock_guard<std::mutex> g(state_mx_);
                auth_.reset();
            }
            return login(deadline);
        }
        return *a;
    }

    // (under auth_lock_) The handshake and the box's profile: a token the portal accepts for this MAC.
    std::pair<std::string, std::string> login(std::optional<double> deadline) {
        auto [endpoint, token, random] = handshake(deadline);
        Json prof = get_profile(endpoint, token, random, deadline);
        check_profile(prof);
        std::lock_guard<std::mutex> g(state_mx_);
        endpoint_ = endpoint;
        profile_ = prof;
        long long mc = st_int(prof.get("max_connections"));
        max_connections = mc ? std::optional<long long>(mc) : std::nullopt;
        auth_ = std::make_pair(endpoint, token);
        log("info", "stalker auth @ " + server + ": ok");
        return *auth_;
    }

    // (endpoint, token, random) from the endpoint found before, else from the first candidate that answers a handshake.
    std::tuple<std::string, std::string, std::string> handshake(std::optional<double> deadline) {
        std::vector<std::string> cands = endpoints_;
        std::string known = endpoint_or("");
        auto it = std::find(cands.begin(), cands.end(), known);
        if (!known.empty() && it != cands.end()) {
            cands.erase(it);
            cands.insert(cands.begin(), known);
        }
        Params params = {{"type", "stb"}, {"action", "handshake"}, {"token", ""}};
        bool refused = false;
        for (const auto& ep : cands) {
            std::pair<Json, bool> got;
            try {
                got = request(ep, params, "", timeout(15.0, deadline));
            } catch (const NetError& e) {
                if (e.down()) throw;
                continue;
            }  // the host itself is down: so is every path; else no portal API at this path
            catch (const ParseError&) {
                continue;
            }
            refused = refused || got.second;
            Json js = got.first.is_object() ? got.first.get("js") : Json();
            std::string token = js.is_object() ? py_str(or_(js.get("token"), Json(""))) : "";
            if (!token.empty() && js.is_object()) return {ep, token, py_str(or_(js.get("random"), Json("")))};
        }
        if (refused) {
            log("warning", "stalker handshake @ " + server + ": refused");
            throw LocalizedError("err_wrong_login");
        }
        log("warning", "stalker handshake @ " + server + ": no portal API answers");
        throw LocalizedError("err_unexpected_response");
    }

    Json get_profile(const std::string& endpoint, const std::string& token, const std::string& random,
                     std::optional<double> deadline) {
        Params params = {{"type", "stb"},           {"action", "get_profile"},   {"hd", "1"},
                         {"ver", FIRMWARE},         {"num_banks", "2"},          {"sn", ""},
                         {"stb_type", "MAG250"},    {"image_version", "218"},    {"video_out", "hdmi"},
                         {"device_id", ""},         {"device_id2", ""},          {"signature", ""},
                         {"auth_second_step", "1"}, {"hw_version", "1.7-BD-00"}, {"not_valid_token", "0"}};
        if (!random.empty()) {
            Json m = Json::object();
            m.set("mac", mac);
            m.set("sn", "");
            m.set("model", "MAG250");
            m.set("type", "STB");
            m.set("uid", "");
            m.set("random", random);
            params.push_back({"metrics", m.dump()});
        }
        auto [data, refused] = request(endpoint, params, token, timeout(20.0, deadline));
        if (refused) {
            log("warning", "stalker auth @ " + server + ": the profile was refused");
            throw LocalizedError("err_wrong_login");
        }
        Json js = data.is_object() ? data.get("js") : Json();
        return js.is_object() ? js : Json::object();
    }

    void check_profile(const Json& prof) {
        std::string why;
        if (!prof.truthy())
            why = "no profile";
        else if (st_flag(prof.get("blocked")))
            why = "blocked";
        else if (st_int(prof.get("status")) != 0)
            why = "status " + py_str(prof.get("status"));
        else if (prof.has("id") && !prof.get("id").truthy())
            why = "the portal does not know this box";
        else
            return;
        log("warning", "stalker auth @ " + server + ": rejected - " + why);
        throw LocalizedError("err_wrong_login");
    }

    // Every row of a paged list, page by page, for at most *limit* (MAX_PAGES) pages.
    std::vector<Json> pages(const Params& params, int limit = 0) {
        std::vector<Json> rows;
        std::vector<std::string> seen;
        int cap = limit ? limit : MAX_PAGES;
        bool broke = false;
        for (int p = 1; p <= cap; p++) {
            Params q = params;
            q.push_back({"p", std::to_string(p)});
            Json js;
            try {
                js = call(q, 30.0);
            } catch (const NetError& e) {
                if (!rows.empty() && not_offered(e)) {
                    broke = true;
                    break;
                }
                throw;
            }
            Json data = data_of(js);
            std::vector<Json> page;
            if (data.is_array())
                for (const auto& d : data.items())
                    if (d.is_object()) page.push_back(d);
            if (page.empty()) {
                broke = true;
                break;
            }
            // a portal that ignores p answers the first page again and again
            std::string mark = py_str(page[0].get("id")) + "\x1f" + py_str(page[0].get("name"));
            if (std::find(seen.begin(), seen.end(), mark) != seen.end()) {
                broke = true;
                break;
            }
            seen.push_back(mark);
            for (auto& r : page) rows.push_back(r);
            if (!js.is_object()) {
                broke = true;
                break;
            }  // a bare list is not paged
            long long total = st_int(js.get("total_items")), per = st_int(js.get("max_page_items"));
            if ((total && static_cast<long long>(rows.size()) >= total) ||
                (!total && per && static_cast<long long>(page.size()) < per)) {
                broke = true;
                break;
            }
        }
        if (!broke) log("warning", "stalker @ " + server + ": stopped after " + std::to_string(cap) + " pages");
        return rows;
    }

    // A row whose *field* is *value* in a list fetched before (memory only), among the lists whose cache key starts with one of
    // *kinds*.
    Json find(const std::vector<std::string>& kinds, const char* field, const Json& value) {
        std::string want = py_str(value);
        return find_row(kinds, [&](const Json& row) { return row.is_object() && py_str(row.get(field)) == want; });
    }

    std::string root() {
        std::string ep = endpoint_or("");
        if (ep.empty()) ep = endpoints_.empty() ? server : endpoints_[0];
        return api_base(ep);
    }

    // ---- account -------------------------------------------------------------------------------------------------------------
    Json user_info(const Json& main) {
        Json prof = profile();
        std::optional<long long> exp;
        const std::pair<const Json*, const char*> sources[] = {{&main, "end_date"},
                                                               {&main, "expire_billing_date"},
                                                               {&prof, "expire_billing_date"},
                                                               {&prof, "end_date"},
                                                               {&main, "phone"}};
        for (const auto& s : sources) {
            exp = expiry(s.first->get(s.second));
            if (exp && *exp) break;
        }
        Json info = Json::object();
        info.set("auth", 1);
        info.set("username", py_str(or_(prof.get("login"), Json(""))));
        info.set("status", "Active");
        if (exp && *exp)
            info.set("exp_date", std::to_string(*exp));
        else
            info.set("exp_date", Json());
        info.set("is_trial", "0");
        info.set("message", "");
        std::optional<long long> mc;
        {
            std::lock_guard<std::mutex> g(state_mx_);
            mc = max_connections;
        }
        if (mc && *mc) info.set("max_connections", std::to_string(*mc));
        return info;
    }
    Json server_info() {
        std::string ep = endpoint_or("");
        auto p = py_urlsplit(ep.empty() ? server : ep);
        if (!p) throw std::runtime_error("ValueError");
        HostPort hp = host_port(p->netloc);
        long long port = hp.bad ? 0 : (hp.port > 0 ? hp.port : (p->scheme == "https" ? 443 : 80));
        Json o = Json::object();
        o.set("url", hp.host);
        o.set("port", std::to_string(port));
        o.set("server_protocol", p->scheme);
        o.set("timezone", py_str(or_(profile().get("default_timezone"), Json(""))));
        o.set("timestamp_now", static_cast<int64_t>(wall()));
        return o;
    }

    // ---- lists ---------------------------------------------------------------------------------------------------------------
    Json categories(const char* kind, const char* action) {
        Json js = call({{"type", kind}, {"action", action}});
        return rows_json(st_categories(js));
    }
    Json all_channels() {
        Json js;
        try {
            js = call({{"type", "itv"}, {"action", "get_all_channels"}}, 60.0);
        } catch (const NetError& e) {
            if (not_offered(e)) return Json::array();
            throw;
        }
        return rows_json(live_rows(data_of(js)));
    }
    std::vector<Json> live_rows(const Json& data) { return st_live_rows(root_(), data); }
    std::vector<Json> live_rows(const std::vector<Json>& data) { return live_rows(rows_json(data)); }

    // Where the portal keeps series: a module of their own (type=series), or among the films with is_series=1 (type=vod).
    std::string series_module() {
        Json got = cached_list({Json("series_module")}, [&](Reply&) { return detect_series(); });
        return got.truthy() && got.at(0).is_string() && got.at(0).str() == "series" ? "series" : "vod";
    }
    Json detect_series() {
        Json one = Json::array();
        Json js;
        try {
            js = call({{"type", "series"}, {"action", "get_categories"}});
        } catch (const NetError& e) {
            if (not_offered(e)) {
                one.push(Json("vod"));
                return one;
            }
            throw;
        } catch (const ParseError&) {
            one.push(Json("vod"));
            return one;
        } catch (const LocalizedError&) {
            one.push(Json("vod"));
            return one;
        }
        Json rows = data_of(js);
        bool has = false;
        if (rows.is_array())
            for (const auto& c : rows.items())
                if (c.is_object() && py_str(or_(c.get("id"), Json("*"))) != "*") {
                    has = true;
                    break;
                }
        one.push(Json(has ? "series" : "vod"));
        return one;
    }
    // A category's films and series rows (the same pages hold both on a portal without a series module).
    Json titles(const std::string& module, const Json& category) {
        std::string cat = category.is_null() ? "*" : py_str(category);
        return cached_list({Json(module), Json("list"), Json(cat)}, [&](Reply&) {
            return rows_json(st_title_rows(root_(), module, cat,
                                           pages({{"type", module},
                                                  {"action", "get_ordered_list"},
                                                  {"category", cat},
                                                  {"genre", "*"},
                                                  {"sortby", "added"},
                                                  {"fav", "0"},
                                                  {"hd", "0"},
                                                  {"not_ended", "0"},
                                                  {"abc", "*"},
                                                  {"years", "*"}})));
        });
    }
    std::vector<Json> drill(const std::string& module, const std::string& movie_id, const std::string& season_id = "0",
                            const std::string& episode_id = "0") {
        try {
            return pages({{"type", module},
                          {"action", "get_ordered_list"},
                          {"movie_id", movie_id},
                          {"season_id", season_id},
                          {"episode_id", episode_id}},
                         SEASON_PAGES);
        } catch (const NetError& e) {
            if (not_offered(e)) return {};
            throw;
        } catch (const ParseError&) {
            return {};
        }
    }

    // ---- what plays a title, across sessions ---------------------------------------------------------------------------------
    // (under known_lock_) By "v<id>" (a film) and "e<id>" (an episode): kept on disk, so Continue watching plays an episode by
    // its id alone.
    void known_set(const std::string& k, const Json& v) {
        for (auto& kv : known_)
            if (kv.first == k) {
                kv.second = v;
                return;
            }
        known_.push_back({k, v});
    }
    void load_known() {
        if (known_loaded_) return;
        known_loaded_ = true;
        auto hit = disk_hit({Json("known_links")}, std::nullopt);
        if (!hit || !hit->data.is_array()) return;
        for (const auto& pair : hit->data.items())
            if (pair.is_array() && pair.size() == 2 && pair.at(1).is_object()) known_set(py_str(pair.at(0)), pair.at(1));
    }
    Json known_get(const std::string& key) {
        std::lock_guard<std::mutex> g(known_lock_);
        load_known();
        for (const auto& kv : known_)
            if (kv.first == key) return kv.second;
        return Json::object();
    }
    void remember(const Json& entries) {
        std::lock_guard<std::mutex> g(known_lock_);
        load_known();
        std::vector<std::pair<std::string, Json>> fresh;
        for (const auto& kv : entries.members()) {
            bool same = false;
            for (const auto& k : known_)
                if (k.first == kv.first) {
                    same = py_eq(k.second, kv.second);
                    break;
                }
            if (!same) fresh.push_back({kv.first, kv.second});
        }
        if (fresh.empty()) return;
        for (const auto& kv : fresh) {
            known_.erase(std::remove_if(known_.begin(), known_.end(), [&](const auto& k) { return k.first == kv.first; }),
                         known_.end());
            known_.push_back(kv);  // newest last
        }
        while (known_.size() > KNOWN_MAX) known_.erase(known_.begin());
        Json body = Json::array();
        for (const auto& kv : known_) {
            Json p = Json::array();
            p.push(Json(kv.first));
            p.push(kv.second);
            body.push(p);
        }
        save_list({Json("known_links")}, wall(), body.dump());
    }

    // ---- playback ------------------------------------------------------------------------------------------------------------
    std::string cached_link(const std::string& key) {
        std::lock_guard<std::mutex> g(link_lock_);
        auto it = links_.find(key);
        if (it != links_.end() && mono() - it->second.first < LINK_CACHE_SECS) return it->second.second;
        return "";
    }
    bool failed_lately(const std::string& key) {
        std::lock_guard<std::mutex> g(link_lock_);
        auto it = failed_.find(key);
        return it != failed_.end() && mono() - it->second < LINK_FAIL_SECS;
    }
    // A playable address for *cmd* from create_link, kept for LINK_CACHE_SECS under *key*. The cmd itself stands in when
    // create_link fails and it is a real address; "" when neither.
    std::string link(const std::string& key, const char* kind, const std::string& cmd, const std::string& series = "",
                     std::optional<double> deadline = std::nullopt) {
        std::string hit = cached_link(key);
        if (!hit.empty()) return hit;
        if (failed_lately(key)) return "";
        if (cmd.empty()) {
            log("warning", "stalker @ " + server + ": nothing known to play " + key);
            return "";
        }
        double dl = deadline ? *deadline : mono() + LINK_BUDGET_SECS;
        std::string url;
        try {
            Json js = call({{"type", kind},
                            {"action", "create_link"},
                            {"cmd", cmd},
                            {"series", series},
                            {"forced_storage", ""},
                            {"disable_ad", "0"},
                            {"download", "0"},
                            {"force_ch_link_check", "0"}},
                           LINK_BUDGET_SECS, dl);
            Json got = js.is_object() ? js.get("cmd") : js;
            url = strip_cmd(got.is_string() ? got : Json(""));
            if (!looks_like_url(url)) {
                log("warning", "stalker create_link " + key + " @ " + server + ": no address");
                url.clear();
            }
        } catch (const std::exception& e) {
            log("warning", "stalker create_link " + key + " @ " + server + " failed - " + redact(e.what()));
            url.clear();
        }
        if (url.empty() && direct_url(strip_cmd(cmd))) url = strip_cmd(cmd);
        double now = mono();
        std::lock_guard<std::mutex> g(link_lock_);
        if (!url.empty()) {
            for (auto it = links_.begin(); it != links_.end();)
                it = (now - it->second.first < LINK_CACHE_SECS) ? std::next(it) : links_.erase(it);
            links_[key] = {now, url};
            failed_.erase(key);
        } else {
            for (auto it = failed_.begin(); it != failed_.end();)
                it = (now - it->second < LINK_FAIL_SECS) ? std::next(it) : failed_.erase(it);
            failed_[key] = now;
        }
        return url;
    }
    // The cmd of an episode's first file (Ministra 5 keeps seasons, episodes and files apart).
    std::string episode_file(const Json& rec, double deadline) {
        Params q = {{"type", py_str(or_(rec.get("module"), Json("vod")))}, {"action", "get_ordered_list"}};
        for (const char* k : {"movie_id", "season_id", "episode_id"})
            if (!rec.get(k).is_null()) q.push_back({k, py_str(rec.get(k))});  // a null is not sent
        q.push_back({"p", "1"});
        Json js;
        try {
            js = call(q, LINK_BUDGET_SECS, deadline);
        } catch (const std::exception& e) {
            log("warning", "stalker episode files @ " + server + " failed - " + redact(e.what()));
            return "";
        }
        Json rows = data_of(js);
        if (rows.is_array())
            for (const auto& f : rows.items())
                if (f.is_object() && f.get("cmd").truthy()) return py_str(f.get("cmd"));
        return "";
    }

    // ---- programme guide -----------------------------------------------------------------------------------------------------
    // A channel's guide rows on *date* (YYYY-MM-DD), as the portal gives them; none where it has no table.
    std::vector<Json> table_rows(const Json& stream_id, const std::string& date) {
        try {
            return pages({{"type", "epg"}, {"action", "get_simple_data_table"}, {"ch_id", py_str(stream_id)}, {"date", date}},
                         EPG_PAGES);
        } catch (const NetError& e) {
            if (!not_offered(e)) throw;
        } catch (const ParseError&) {
        }
        return {};
    }
    // A portal's programmes as Xtream's epg_listings.
    Json programmes(const Json& rows, const Json& stream_id) {
        Json row = find({"itv_all", "itv_genre"}, "stream_id", stream_id);
        std::string channel = py_str(or_(row.is_object() ? row.get("epg_channel_id") : Json(), stream_id));
        return rows_json(st_programmes(rows, channel));
    }

    // ---- archive -------------------------------------------------------------------------------------------------------------
    static long long day_number(double t) { return static_cast<long long>(std::floor(t / 86400.0)); }
    static std::string day_string(long long z) {  // YYYY-MM-DD of days since 1970-01-01 (proleptic Gregorian)
        long long zz = z + 719468, era = (zz >= 0 ? zz : zz - 146096) / 146097;
        unsigned doe = static_cast<unsigned>(zz - era * 146097);
        unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
        long long y = static_cast<long long>(yoe) + era * 400;
        unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
        unsigned d = doy - (153 * mp + 2) / 5 + 1, m = mp < 10 ? mp + 3 : mp - 9;
        if (m <= 2) y++;
        if (y < 1 || y > 9999) throw std::runtime_error("OverflowError");
        char b[32];
        std::snprintf(b, sizeof b, "%04lld-%02u-%02u", y, m, d);
        return b;
    }
    static std::string day_of(double t) { return day_string(day_number(t)); }
    // The guide days a programme on at *stamp* may be listed under: its own UTC day, the day before, the day after.
    static std::vector<std::string> days_around(double stamp) {
        if (!std::isfinite(stamp)) throw std::runtime_error("ValueError");
        long long d = day_number(std::nearbyint(stamp * 1e6) / 1e6);
        return {day_string(d), day_string(d - 1), day_string(d + 1)};
    }
    // _table_rows, kept a few minutes: a scrub, the next programme and the archive's list read the same days.
    std::vector<Json> day_rows(const Json& stream_id, const std::string& day) {
        auto key = std::make_pair(py_str(stream_id), day);
        double keep = day < day_of(wall()) ? ARCHIVE_PAST_SECS : ARCHIVE_TODAY_SECS;
        {
            std::lock_guard<std::mutex> g(link_lock_);
            auto it = days_.find(key);
            if (it != days_.end() && mono() - it->second.first < keep) return it->second.second;
        }
        std::vector<Json> rows = table_rows(stream_id, day);
        double now = mono();
        std::lock_guard<std::mutex> g(link_lock_);
        for (auto it = days_.begin(); it != days_.end();)
            it = (now - it->second.first < ARCHIVE_PAST_SECS) ? std::next(it) : days_.erase(it);
        days_[key] = {now, rows};
        return rows;
    }
    // The first address create_link gives for one of *cmds*, or "". Raises a network failure when that is all the portal gave.
    std::string archive_create_link(const std::vector<std::string>& cmds) {
        double deadline = mono() + ARCHIVE_BUDGET_SECS;
        std::optional<NetError> down;
        for (const auto& cmd : cmds) {
            Json js;
            try {
                js = call({{"type", "tv_archive"},
                           {"action", "create_link"},
                           {"cmd", cmd},
                           {"series", ""},
                           {"forced_storage", ""},
                           {"disable_ad", "0"},
                           {"download", "0"},
                           {"force_ch_link_check", "0"}},
                          ARCHIVE_BUDGET_SECS, deadline);
            } catch (const NetError& e) {
                if (e.down()) {
                    down = e;
                    break;
                }  // the portal is not answering at all
                log("warning", "stalker tv_archive create_link @ " + server + " failed - " + redact(e.what()));
                continue;
            } catch (const std::exception& e) {
                log("warning", "stalker tv_archive create_link @ " + server + " failed - " + redact(e.what()));
                continue;
            }
            std::string url = archive_address(js);
            if (!url.empty()) {
                log("info", "stalker tv_archive @ " + server + ": a link");
                return url;
            }
            log("info", "stalker tv_archive create_link @ " + server + ": no address");
        }
        if (down) throw *down;
        return "";
    }
};

}  // namespace arm
