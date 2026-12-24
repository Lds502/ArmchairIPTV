// make_client of providers/client.py: the client for a stored playlist, with the Nerd page's user agent, headers and proxy on its
// connection, and its stream addresses passed through Nerd's rewrite rules and udpxy. Also DemoClient.
#pragma once
#include <filesystem>
#include <memory>
#include "clients.h"
#include "stalker_client.h"
#include "nerd_logic.h"
#include "url_rewrite_logic.h"

namespace arm {

// A no-account "try it out" provider: one Live category of public HLS test streams. Everything else is empty.
class DemoClient : public OfflineClient {
public:
    std::function<std::string(const std::string&)> tr = [](const std::string& k) { return k; };
    static const std::vector<std::pair<std::string, std::string>>& streams() {
        static const std::vector<std::pair<std::string, std::string>> v = {
            {"Big Buck Bunny", "https://test-streams.mux.dev/x36xhzz/x36xhzz.m3u8"},
            {"Apple BipBop", "https://devstreaming-cdn.apple.com/videos/streaming/examples/bipbop_4x3/bipbop_4x3_variant.m3u8"},
            {"Sintel", "https://bitdash-a.akamaihd.net/content/sintel/hls/playlist.m3u8"},
            {"Art of Motion",
             "https://bitdash-a.akamaihd.net/content/MI201109210084_1/m3u8s/f08e80da-bf1d-4e3d-8899-f0f6155f6efa.m3u8"},
            {"Tears of Steel", "https://test-streams.mux.dev/tos_ismc/main.m3u8"}};
        return v;
    }
    Json live_categories() override {
        Json c = Json::object();
        c.set("category_id", "demo");
        c.set("category_name", tr("demo_channels"));
        Json a = Json::array();
        a.push(c);
        return a;
    }
    Json live_streams(const Json&) override {
        Json a = Json::array();
        int64_t i = 0;
        for (const auto& s : streams()) {
            i++;
            Json r = Json::object();
            r.set("stream_id", i);
            r.set("num", i);
            r.set("name", s.first);
            r.set("stream_icon", "");
            r.set("category_id", "demo");
            r.set("epg_channel_id", "");
            a.push(r);
        }
        return a;
    }
    std::string live_url(const Json& id, const std::string&) override {
        auto n = py_int(id);
        if (!n || *n < 1 || *n > static_cast<long long>(streams().size())) return "";
        return streams()[static_cast<size_t>(*n - 1)].second;
    }
};

// A client with Nerd's list and address hooks around it (_nerd_lists): channel lists get picons, guide mapping and the user's
// numbers; play addresses go through the source's rewrite rules, and live ones then through udpxy.
class NerdClient : public Client {
public:
    NerdClient(std::unique_ptr<Client> inner, const Settings* settings, Json source, std::string pid, bool windows = false)
        : inner_(std::move(inner)), s_(settings), source_(std::move(source)), pid_(std::move(pid)), windows_(windows) {}

    Json live_streams(const Json& category) override {
        Json rows = inner_->live_streams(category);
        Nerd n{s_};
        if (rows.is_array()) {
            std::vector<Json> v;
            for (size_t i = 0; i < rows.size(); i++) v.push_back(rows.at(i));
            decorate(v, n, pid_, windows_);
            Json out = Json::array();
            for (auto& r : v) out.push(r);
            return out;
        }
        // not a list (a provider answered something else): Python goes on to read it as one and fails as soon as it has anything
        // to do
        if (!rows.truthy()) return rows;
        NumMap numbers = (pid_.empty() || !n.on()) ? NumMap{} : chno_stored(n.s, pid_);
        if (!numbers.empty()) chno_applied().insert(pid_);
        if (!numbers.empty() || chno_applied().count(pid_)) throw std::runtime_error("AttributeError: rows");
        if (!n.on()) return rows;
        std::string folder = py_strip(n.get("nerd_picon_dir"));
        auto index = folder.empty() ? std::map<std::string, std::string>{} : picon_index(folder);
        if (index.empty() && epg_map(n, pid_).empty()) return rows;
        throw std::runtime_error("AttributeError: rows");
    }
    std::string live_url(const Json& id, const std::string& fmt = "") override {
        Nerd n{s_};
        return udpxy_url(rw::rewrite(inner_->live_url(id, fmt), source_, n.on()), n, source_);
    }
    std::string vod_url(const Json& id, const Json& ext) override {
        return rw::rewrite(inner_->vod_url(id, ext), source_, Nerd{s_}.on());
    }
    std::string episode_url(const Json& id, const Json& ext) override {
        return rw::rewrite(inner_->episode_url(id, ext), source_, Nerd{s_}.on());
    }
    std::vector<std::string> timeshift_urls(const Json& id, const NaiveTime& start, long long minutes) override {
        auto urls = inner_->timeshift_urls(id, start, minutes);
        bool on = Nerd{s_}.on();
        for (auto& u : urls) u = rw::rewrite(u, source_, on);
        return urls;
    }

    Client& inner() { return *inner_; }
    Json live_categories() override { return inner_->live_categories(); }
    Json vod_categories() override { return inner_->vod_categories(); }
    Json series_categories() override { return inner_->series_categories(); }
    Json vod_streams(const Json& c) override { return inner_->vod_streams(c); }
    Json series_list(const Json& c) override { return inner_->series_list(c); }
    Json vod_info(const Json& id) override { return inner_->vod_info(id); }
    Json series_info(const Json& id) override { return inner_->series_info(id); }
    void refetch_after(double when) override { inner_->refetch_after(when); }
    Json short_epg(const Json& id, int limit) override { return inner_->short_epg(id, limit); }
    Json epg_table(const Json& id) override { return inner_->epg_table(id); }
    Json authenticate() override { return inner_->authenticate(); }
    Json account_info() override { return inner_->account_info(); }
    void clear_list_cache() override { inner_->clear_list_cache(); }
    void release_lists() override { inner_->release_lists(); }
    std::string xmltv() override { return inner_->xmltv(); }
    std::string server_address() const override { return inner_->server_address(); }

private:
    std::unique_ptr<Client> inner_;
    const Settings* s_;
    Json source_;
    std::string pid_;
    bool windows_;
};

struct ClientDeps {
    std::function<std::unique_ptr<HttpTransport>()> new_http;  // one connection (session) per client
    const Settings* settings = nullptr;                        // the Nerd page's values
    std::string cache_dir;  // where lists_<id>.json go (the guide cache folder); empty = no disk copy
    // The box (enigma2, tvheadend, hdhomerun) and Stalker clients: provided once they are ported.
    std::function<std::unique_ptr<Client>(const Json& playlist, HttpTransport&)> make_box, make_stalker;
    bool windows = false;
};

// The client and the connection it uses (the connection outlives the client's last call: keep both together).
struct Made {
    std::unique_ptr<HttpTransport> http;
    std::unique_ptr<NerdClient> client;
    ~Made() {
        client.reset();
        http.reset();
    }
};

inline std::optional<std::string> list_cache_path(const Json& playlist, const ClientDeps& d) {
    Json id = playlist.is_object() ? playlist.get("id") : Json();
    if (!id.truthy() || d.cache_dir.empty()) return std::nullopt;
    if (!fsu::make_dirs(d.cache_dir)) return std::nullopt;
    return d.cache_dir + "/lists_" + py_str(id) + ".json";
}

inline std::unique_ptr<Made> make_client(const Json& playlist, const ClientDeps& d) {
    auto made = std::make_unique<Made>();
    made->http = d.new_http();
    HttpTransport& http = *made->http;
    std::string kind = playlist.is_object() && playlist.get("kind").is_string() ? playlist.get("kind").str() : "";
    std::unique_ptr<Client> client;
    auto text = [&](const char* key) { return playlist.is_object() ? py_str(or_(playlist.get(key), Json(""))) : std::string(); };
    if (kind == "m3u")
        client = std::make_unique<M3UClient>(text("server"), http);
    else if (is_box_kind(kind)) {
        if (d.make_box)
            client = d.make_box(playlist, http);
        else {
            Json opts = playlist.get("options").truthy() ? playlist.get("options") : Json::object();
            if (kind == "enigma2")
                client = std::make_unique<Enigma2Client>(http, text("server"), text("username"), text("password"), opts);
            else if (kind == "tvheadend")
                client = std::make_unique<TvheadendClient>(http, text("server"), text("username"), text("password"), opts);
            else
                client = std::make_unique<HDHomeRunClient>(http, text("server"), text("username"), text("password"), opts);
        }
    } else if (kind == "stalker") {
        if (d.make_stalker)
            client = d.make_stalker(playlist, http);
        else
            client = std::make_unique<StalkerClient>(text("server"), text("mac"), http, list_cache_path(playlist, d));
    } else {
        for (const char* k : {"server", "username", "password"})
            if (!playlist.is_object() || !playlist.has(k)) throw std::runtime_error("KeyError: " + std::string(k));
        client = std::make_unique<XtreamClient>(py_str(playlist.get("server")), py_str(playlist.get("username")),
                                                py_str(playlist.get("password")), http, list_cache_path(playlist, d));
    }
    // the Nerd page's session settings (only the clients that make requests have a session: not the demo or an empty one)
    Json source = playlist.is_object() && playlist.get("options").is_object() ? playlist.get("options") : Json::object();
    source.set("_kind", Json(kind.empty() ? "xtream" : kind));
    Nerd n{d.settings};
    if (n.on()) {
        std::string ua = n.user_agent(source);
        const Json own = source.get("user_agent");
        std::string send_ua;
        if (ua != DEFAULT_UA && (source.get("_kind") != Json("stalker") || own.truthy())) send_ua = ua;
        Params hs;
        const Json hj = n.headers(source);
        for (const auto& kv : hj.members()) hs.push_back({kv.first, py_str(kv.second)});
        http.apply_session(send_ua, hs, n.proxy(source));
    }
    std::string pid = playlist.is_object() && playlist.get("id").truthy() ? py_str(playlist.get("id")) : "";
    made->client = std::make_unique<NerdClient>(std::move(client), d.settings, source, pid, d.windows);
    return made;
}

}  // namespace arm
