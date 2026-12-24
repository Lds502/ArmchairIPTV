// The provider clients of dopeiptv's providers/client.py: Xtream over HTTP, an M3U playlist, and the do-nothing client.
// They speak to the network only through HttpTransport and to disk only for the list cache, so they run the same in tests.
#pragma once
#include <memory>
#include "catalog.h"
#include "client_logic.h"
#include "list_cache.h"

namespace arm {

// What a client gives the rest of the app: the Catalog's view plus the account, the guide download and the Refresh button.
struct Client : CatalogClient {
    virtual Json authenticate() = 0;
    virtual Json account_info() = 0;
    virtual void clear_list_cache() = 0;
    virtual std::string xmltv() = 0;
    virtual std::string server_address() const = 0;
};

class OfflineClient : public Client {
public:
    Json authenticate() override { return Json::object(); }
    Json account_info() override { return Json::object(); }
    void clear_list_cache() override {}
    Json live_categories() override { return Json::array(); }
    Json live_streams(const Json&) override { return Json::array(); }
    Json vod_categories() override { return Json::array(); }
    Json vod_streams(const Json&) override { return Json::array(); }
    Json series_categories() override { return Json::array(); }
    Json series_list(const Json&) override { return Json::array(); }
    Json series_info(const Json&) override { return Json::object(); }
    Json vod_info(const Json&) override { return Json::object(); }
    Json short_epg(const Json&, int) override { return Json::array(); }
    Json epg_table(const Json&) override { return Json::array(); }
    std::string xmltv() override { return ""; }
    std::string live_url(const Json&, const std::string&) override { return ""; }
    std::string vod_url(const Json&, const Json&) override { return ""; }
    std::string episode_url(const Json&, const Json&) override { return ""; }
    std::vector<std::string> timeshift_urls(const Json&, const NaiveTime&, long long) override { return {}; }
    void refetch_after(double) override {}
    std::string server_address() const override { return ""; }
};

class XtreamClient : public ListCache, public Client {
public:
    static constexpr double NET_COOLDOWN_SECS = 30;
    std::string username, password;
    std::optional<long long> max_connections;  // how many streams the account allows at once, when it says

    XtreamClient(const std::string& srv, std::string user, std::string pass, HttpTransport& http,
                 std::optional<std::string> cache_path = std::nullopt)
        : ListCache(std::move(cache_path)), username(std::move(user)), password(std::move(pass)), http_(http) {
        server = XtreamAddress::clean_server(srv);
        log_name = "xtream";
    }

    // Strip the username/password from a string before logging it (a one- or two-letter value would mask every "p" in the line).
    std::string redact(std::string text) const {
        for (const std::string* secret : {&password, &username})
            if (cp_len(*secret) > 3) text = replace_all(text, *secret, "***");
        return text;
    }

    Json authenticate() override {
        Json data = api({});
        if (!data.is_object() || !data.has("user_info")) {
            log("warning", "xtream auth @ " + server + ": unexpected response (no user_info)");
            throw LocalizedError("err_unexpected_response");
        }
        Json ui = data.get("user_info");
        if (!ui.is_object()) throw std::runtime_error("AttributeError");
        if (py_str(ui.has("auth") ? ui.get("auth") : Json(0)) != "1") {
            log("warning", "xtream auth @ " + server + ": rejected (auth != 1)");
            throw LocalizedError("err_wrong_login");
        }
        auto n = py_int(or_(ui.get("max_connections"), Json(0)));
        max_connections = (n && *n) ? n : std::nullopt;
        log("info", "xtream auth @ " + server + ": ok");
        return data;
    }
    // The account status: user_info plus server_info; {} on any error rather than raising.
    Json account_info() override {
        Json data;
        try {
            data = api({});
        } catch (const std::exception& e) {
            log("warning", "xtream account_info @ " + server + " failed: " + redact(e.what()));
            return Json::object();
        }
        if (!data.is_object()) return Json::object();
        Json o = Json::object();
        o.set("user_info", or_(data.get("user_info"), Json::object()));
        o.set("server_info", or_(data.get("server_info"), Json::object()));
        return o;
    }
    void clear_list_cache() override { ListCache::clear_list_cache(); }
    void refetch_after(double when) override { set_refetch_after(when); }

    Json live_categories() override { return plain_list("get_live_categories"); }
    Json live_streams(const Json& category) override { return category_list("get_live_streams", category); }
    Json vod_categories() override { return plain_list("get_vod_categories"); }
    Json vod_streams(const Json& category) override { return category_list("get_vod_streams", category); }
    Json series_categories() override { return plain_list("get_series_categories"); }
    Json series_list(const Json& category) override { return category_list("get_series", category); }
    Json series_info(const Json& id) override {
        return or_(api({{"action", Json("get_series_info")}, {"series_id", id}}), Json::object());
    }
    Json vod_info(const Json& id) override {
        return or_(api({{"action", Json("get_vod_info")}, {"vod_id", id}}), Json::object());
    }
    Json short_epg(const Json& id, int limit) override {
        return listings(
            api({{"action", Json("get_short_epg")}, {"stream_id", id}, {"limit", Json(static_cast<int64_t>(limit))}}));
    }
    Json epg_table(const Json& id) override {
        return listings(api({{"action", Json("get_simple_data_table")}, {"stream_id", id}}));
    }

    // The provider's full XMLTV guide.
    std::string xmltv() override {
        double t0 = mono();
        HttpResponse r;
        try {
            r = http_.get(server + "/xmltv.php", {{"username", username}, {"password", password}}, 20, 180);
        } catch (const NetError& e) {
            log("warning", "xtream xmltv @ " + server + ": request failed - " + e.kind + ": " + redact(e.what()));
            throw;
        }
        if (r.status != 200) log("warning", "xtream xmltv @ " + server + ": HTTP " + std::to_string(r.status));
        raise_for_status(r);
        (void)t0;
        return r.body;
    }

    std::string live_url(const Json& id, const std::string& fmt) override {
        return server + "/live/" + username + "/" + password + "/" + py_str(id) + "." + (fmt == "m3u8" ? "m3u8" : "ts");
    }
    std::string vod_url(const Json& id, const Json& ext) override {
        return server + "/movie/" + username + "/" + password + "/" + py_str(id) + "." + (ext.truthy() ? py_str(ext) : "mp4");
    }
    std::string episode_url(const Json& id, const Json& ext) override {
        return server + "/series/" + username + "/" + password + "/" + py_str(id) + "." + (ext.truthy() ? py_str(ext) : "mp4");
    }
    std::string server_address() const override { return server; }

    // Catch-up addresses in preference order: the /timeshift path (with the stamp in local and in UTC time), then timeshift.php.
    std::vector<std::string> timeshift_urls(const Json& stream_id, const NaiveTime& start_dt, long long duration_min) override {
        std::string dur = std::to_string(duration_min);
        long long start = static_cast<long long>(start_dt.timestamp());
        std::string stamp = start_dt.format("%Y-%m-%d:%H-%M");
        std::time_t st = static_cast<std::time_t>(start);
        std::tm tm{};
        gmtime_r(&st, &tm);
        char b[32];
        std::strftime(b, sizeof b, "%Y-%m-%d:%H-%M", &tm);
        std::string stamp_utc = b, id = py_str(stream_id);
        std::string base = server + "/timeshift/" + username + "/" + password;
        auto php = [&](const std::string& s) {
            return server + "/streaming/timeshift.php?username=" + username + "&password=" + password + "&stream=" + id +
                   "&start=" + s + "&duration=" + dur;
        };
        std::vector<std::string> out = {base + "/" + dur + "/" + stamp + "/" + id + ".ts",
                                        base + "/" + dur + "/" + stamp + "/" + id + ".m3u8"};
        if (stamp_utc != stamp) {
            out.push_back(base + "/" + dur + "/" + stamp_utc + "/" + id + ".ts");
            out.push_back(base + "/" + dur + "/" + stamp_utc + "/" + id + ".m3u8");
        }
        out.push_back(php(stamp));
        if (stamp_utc != stamp) out.push_back(php(stamp_utc));
        return out;
    }

private:
    using KV = std::vector<std::pair<std::string, Json>>;

    static void raise_for_status(const HttpResponse& r) {
        if (r.status >= 400 && r.status < 600)
            throw NetError("HTTPError", std::to_string(r.status) + (r.status < 500 ? " Client Error" : " Server Error"));
    }
    Json plain_list(const char* action) {
        return cached_list({Json(action)}, [&](Reply& rep) { return api({{"action", Json(action)}}, &rep); });
    }
    Json category_list(const char* action, const Json& category) {
        KV p{{"action", Json(action)}};
        if (category.truthy()) p.push_back({"category_id", category});
        return cached_list({Json(action), category}, [&](Reply& rep) { return api(p, &rep); });
    }
    static Json listings(const Json& data) {  // some panels answer an unknown stream with a bare []: no listings then
        Json rows = data.is_object() ? data.get("epg_listings") : Json();
        return rows.is_array() ? rows : Json::array();
    }

    // The single choke point for every Xtream call.
    Json api(const KV& params, Reply* reply = nullptr) {
        Params query{{"username", username}, {"password", password}};
        for (const auto& kv : params) {
            if (kv.second.is_null()) continue;  // requests drops a parameter whose value is None
            bool replaced = false;
            for (auto& q : query)
                if (q.first == kv.first) {
                    q.second = py_str(kv.second);
                    replaced = true;
                }
            if (!replaced) query.push_back({kv.first, py_str(kv.second)});
        }
        std::string action = "authenticate";
        for (const auto& kv : params)
            if (kv.first == "action" && kv.second.truthy()) action = py_str(kv.second);
        double now = mono();
        if (now < net_down_until_) {
            char b[32];
            std::snprintf(b, sizeof b, "%.0f", net_down_until_ - now);
            throw NetError("ConnectionError", std::string("err_provider_cooldown ") + b);
        }
        double t0 = mono();
        double read_to = (action == "get_live_streams" || action == "get_vod_streams" || action == "get_series") ? 60 : 20;
        HttpResponse r;
        try {
            r = http_.get(server + "/player_api.php", query, 10, read_to);
        } catch (const NetError& e) {
            if (e.down()) {
                net_down_until_ = mono() + NET_COOLDOWN_SECS;
                log("warning", "xtream " + action + " @ " + server + ": request failed - " + e.kind + ": " + redact(e.what()) +
                                   " (failing fast for the next 30 s)");
            } else
                log("warning", "xtream " + action + " @ " + server + ": request failed - " + e.kind + ": " + redact(e.what()));
            throw;
        }
        net_down_until_ = 0.0;  // the server answered: lift any cooldown
        double ms = (mono() - t0) * 1000;
        if (r.status != 200) {
            char b[32];
            std::snprintf(b, sizeof b, "%.0f", ms);
            log("warning", "xtream " + action + " @ " + server + ": HTTP " + std::to_string(r.status) + " (" + b + " ms)");
        }
        raise_for_status(r);
        auto data = parse_reply(r);
        if (!data) {
            log("warning", "xtream " + action + " @ " + server + ": non-JSON reply (content-type=" +
                               (r.content_type.empty() ? "?" : r.content_type) + ", " + std::to_string(r.body.size()) +
                               " bytes) - usually a captive portal, wrong URL, or the provider is down");
            throw ParseError("non-JSON reply");
        }
        if (reply) {
            reply->set = true;
            reply->resp = r;
        }
        return *data;
    }

    // r.json(): the text in the declared charset (else UTF-8, a BOM allowed), parsed as JSON.
    static std::optional<Json> parse_reply(const HttpResponse& r) {
        std::string text;
        if (!r.encoding.empty())
            text = decode_charset(r.body, r.encoding);
        else {
            std::string b = r.body;
            if (b.compare(0, 3, "\xEF\xBB\xBF") == 0) b = b.substr(3);
            if (!utf8_valid(b)) return std::nullopt;
            text = b;
        }
        return Json::parse(text);
    }

    HttpTransport& http_;
    double net_down_until_ = 0.0;
};

// A plain M3U/M3U8 playlist (a web address, a file: address or a path) in place of an Xtream API: live channels only; the guide
// can still come from the playlist's own XMLTV address.
class M3UClient : public OfflineClient {
public:
    static constexpr double RETRY_SECS = 60.0;  // a failed download is tried again after this long, not on every call
    std::string server;
    Logger log = [](const std::string&, const std::string&) {};
    std::function<double()> wall = [] {
        using namespace std::chrono;
        return duration_cast<duration<double>>(system_clock::now().time_since_epoch()).count();
    };
    std::function<double()> mono = [] {
        using namespace std::chrono;
        return duration_cast<duration<double>>(steady_clock::now().time_since_epoch()).count();
    };

    M3UClient(const std::string& url, HttpTransport& http) : server(py_strip(url)), http_(http) {}

    const std::string& epg_url() const { return list_.epg_url; }
    void prepare_guide() { ensure(true); }  // what the guide does before it reads epg_url(): load the list when it is not
    size_t channel_count() const { return list_.channels.size(); }

    // Fetching and parsing the list is this provider's "auth": it proves the address is reachable and yields at least one
    // channel.
    Json authenticate() override {
        std::string old_epg = list_.epg_url;
        std::vector<Json> old = list_.channels;
        std::string text = fetch();
        if (!list_.parse(text)) {  // a refresh that comes back empty keeps the lineup it had
            list_.channels = old;
            list_.epg_url = old_epg;
            throw LocalizedError("err_m3u_no_channels");
        }
        loaded_ = true;
        stale_ = false;
        Json ua = Json::object();
        ua.set("auth", 1);
        Json o = Json::object();
        o.set("user_info", ua);
        return o;
    }
    void clear_list_cache() override {
        stale_ = true;
        failed_at_ = 0.0;
    }  // Refresh: download again on the next call; the channels stay served until the new copy parses

    Json live_categories() override {
        ensure(true);
        Json out = Json::array();
        for (const auto& c : list_.live_categories()) out.push(c);
        return out;
    }
    Json live_streams(const Json& category) override {
        ensure(true);
        Json out = Json::array();
        if (category.is_null()) {
            for (const auto& c : list_.live_streams()) out.push(c);
        } else if (category.is_string()) {
            for (const auto& c : list_.live_streams(category.str())) out.push(c);
        }
        return out;
    }
    std::string live_url(const Json& id, const std::string&) override {
        ensure(false);
        auto n = py_int(id);
        return n ? list_.live_url(std::to_string(*n)) : std::string();
    }
    std::vector<std::string> timeshift_urls(const Json& id, const NaiveTime& start, long long minutes) override {
        ensure(false);
        auto n = py_int(id);
        if (!n) return {};
        return list_.timeshift_urls(std::to_string(*n), static_cast<std::time_t>(static_cast<long long>(start.timestamp())),
                                    static_cast<int>(minutes), static_cast<std::time_t>(static_cast<long long>(wall())));
    }
    std::string server_address() const override { return server; }

private:
    // Load the list if there is none; with refresh also re-download it after clear_list_cache(). URL lookups pass false: they run
    // when something plays and must never wait on a download the category reload is already doing.
    void ensure(bool refresh) {
        if (loaded_ && (!stale_ || !refresh)) return;
        std::lock_guard<std::mutex> g(load_lock_);
        if (loaded_ && (!stale_ || !refresh)) return;
        if (failed_at_ != 0.0 && mono() - failed_at_ < RETRY_SECS) return;
        try {
            authenticate();
            failed_at_ = 0.0;
        } catch (const std::exception& e) {
            failed_at_ = mono();
            log("warning", std::string("m3u: loading the playlist failed - ") + e.what());
        }
    }

    static std::string unquote(const std::string& s) {
        std::string o;
        for (size_t i = 0; i < s.size(); i++) {
            if (s[i] == '%' && i + 2 < s.size() + 0 && std::isxdigit(static_cast<unsigned char>(s[i + 1])) &&
                std::isxdigit(static_cast<unsigned char>(s[i + 2]))) {
                o += static_cast<char>(std::stoi(s.substr(i + 1, 2), nullptr, 16));
                i += 2;
            } else
                o += s[i];
        }
        return o;
    }
    static std::string cp1252_replace(const std::string& raw) { return decode_charset(raw, "windows-1252"); }

    std::string fetch() {
        std::string url = server;
        if (starts_with(url, "http://") || starts_with(url, "https://")) {
            HttpResponse r = http_.get(url, {}, 20, 180);
            if (r.status >= 400 && r.status < 600) throw NetError("HTTPError", std::to_string(r.status) + " Error");
            std::string b = r.body;
            if (b.compare(0, 3, "\xEF\xBB\xBF") == 0) b = b.substr(3);
            if (utf8_valid(b)) return b;  // UTF-8 first, whatever the server claims
            return r.encoding.empty() ? cp1252_replace(r.body) : decode_charset(r.body, r.encoding);
        }
        if (starts_with(
                url, "file:")) {  // file:///C:/My%20Lists/tv.m3u: the path is unquoted and, on Windows, loses its leading slash
            std::string rest = url.substr(5);
            if (starts_with(rest, "//")) {
                size_t slash = rest.find('/', 2);
                rest = slash == std::string::npos ? "" : rest.substr(slash);
            }
            size_t cut = rest.find_first_of("?#");
            if (cut != std::string::npos) rest.resize(cut);
            url = unquote(rest);
#ifdef _WIN32
            if (url.size() > 2 && url[0] == '/' && url[2] == ':') url = url.substr(1);
            for (auto& c : url)
                if (c == '/') c = '\\';
#endif
        }
        auto raw = fsu::read(url);
        if (!raw) throw std::runtime_error("FileNotFoundError: " + url);
        std::string b = *raw;
        if (b.compare(0, 3, "\xEF\xBB\xBF") == 0) b = b.substr(3);
        return utf8_valid(b) ? b : cp1252_replace(*raw);
    }

    HttpTransport& http_;
    M3UPlaylist list_;
    bool loaded_ = false, stale_ = false;
    double failed_at_ = 0.0;
    std::mutex load_lock_;
};

}  // namespace arm
