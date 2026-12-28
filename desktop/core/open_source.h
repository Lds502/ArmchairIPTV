// backend.py open_source: the client, the saved lists, the stores, the catalog and the guide of whichever playlist is opened.
// Everything the catalog points at lives in one Source, so it is all dropped together.
#pragma once
#include <memory>
#include <thread>
#include "app_source.h"
#include "box_clients.h"
#include "catalog.h"
#include "epg_guide.h"
#include "make_client.h"
#include "demo_client.h"
#include "playlist_cache.h"

namespace arm {

struct OpenOptions {
    bool demo = false;
    std::string demo_art;  // the demo's pictures (a folder), when there is one
    std::string server, user, password, playlist, user_agent;
    std::string cache_root;  // where the playlists' lists are kept; empty = no disk copy
    std::string guide_dir;   // where epg_<id>.xml go
    bool light = false;
    std::function<void(const std::string&)> slow_log;
    ClientDeps deps;                                          // new_http, settings, windows ...
    std::function<void(const Catalog&)> after_saved_refresh;  // the search index is built behind the scenes
};

struct Source {
    std::string name, pid;
    std::unique_ptr<Made> made;  // connection + client
    std::unique_ptr<Client> demo;
    std::unique_ptr<CachedClient> saved;
    std::unique_ptr<FavoriteStore> favs, movie_favs, series_favs;
    std::unique_ptr<HistoryStore> hist;
    std::unique_ptr<epg::XmltvGuide> guide;
    std::unique_ptr<Catalog> catalog;
    std::thread renewer;
    Client* client() { return demo ? static_cast<Client*>(demo.get()) : static_cast<Client*>(made->client.get()); }
    ~Source() {
        if (saved) saved->stop();
        if (renewer.joinable()) renewer.join();
        catalog.reset();
        guide.reset();
        saved.reset();
        made.reset();
    }
};

// Sign in to the chosen source. Throws NoPlaylists / SourceError / the client's own failures.
inline std::unique_ptr<Source> open_source(Settings& settings, const OpenOptions& o) {
    auto src = std::make_unique<Source>();
    Json pl = Json::object();
    if (o.demo) {
        src->demo = std::make_unique<ShowcaseClient>(o.demo_art);
        src->pid = "demo";
        src->name = "Demo";
    } else {
        if (!o.server.empty()) {
            pl.set("id", "spike");
            pl.set("kind", "xtream");
            pl.set("server", o.server);
            pl.set("username", o.user);
            pl.set("password", o.password);
            pl.set("name", o.server);
        } else {
            PlaylistStore store(settings);
            pl = pick_playlist(store, o.playlist);
        }
        src->pid = py_str(pl.get("id"));
        src->name = py_str(or_(pl.get("name"), pl.get("id")));
        src->made = make_client(pl, o.deps);
    }
    Client* client = src->client();
    HttpTransport* http = src->made ? src->made->http.get() : nullptr;
    if (!o.user_agent.empty() && http) http->apply_session(o.user_agent, {}, "");
    std::unique_ptr<PatientHttp> patient;
    Json info = client->authenticate();
    Client* use = client;
    if (!o.cache_root.empty() && !o.demo) {
        std::string folder = plc::source_folder(o.cache_root, src->pid, py_str(or_(pl.get("server"), Json(o.server))),
                                                py_str(or_(pl.get("username"), Json(o.user))));
        src->saved =
            std::make_unique<CachedClient>(*client, folder, 24 * 3600.0) /* renewed in the background once it is a day old */;
        if (o.slow_log) src->saved->log = o.slow_log;
        use = src->saved.get();
    }
    src->favs = std::make_unique<FavoriteStore>(settings, "favorites_" + src->pid);
    src->hist = std::make_unique<HistoryStore>(settings, "history_" + src->pid);
    src->movie_favs = std::make_unique<FavoriteStore>(settings, "movie_favorites_" + src->pid, "stream_id");
    src->series_favs = std::make_unique<FavoriteStore>(settings, "series_favorites_" + src->pid, "series_id");
    src->catalog = std::make_unique<Catalog>(*use, src->favs.get(), src->hist.get());
    Catalog& c = *src->catalog;
    c.movie_favs = src->movie_favs.get();
    c.series_favs = src->series_favs.get();
    c.saved = src->saved.get();
    c.stream_note = stream_note(client->server_address(), info);
    c.server_offset = server_clock_offset(info);
    c.pid = src->pid;
    if (!o.demo) {
        // the guide: the playlist's own address, a box's own guide, or the Xtream xmltv.php
        epg::Origin og;
        Client* inner = src->made ? &src->made->client->inner() : nullptr;
        if (auto* m3u = dynamic_cast<M3UClient*>(inner)) {
            og.has_epg_url = true;
            og.prepare = [m3u] { m3u->prepare_guide(); };
            og.epg_url = [m3u] { return m3u->epg_url(); };
        } else if (auto* box = dynamic_cast<BoxClient*>(inner)) {
            og.has_epg_url = true;
            og.prepare = [box] { box->prepare_guide(); };
            og.epg_url = [] { return std::string(); };
            og.own_guide = [box](std::function<void(int)> p) { return box->own_guide(std::move(p)); };
        } else if (dynamic_cast<StalkerClient*>(inner)) {
            og.has_epg_url = true;
            og.epg_url = [] { return std::string(); };
        } else if (auto* x = dynamic_cast<XtreamClient*>(inner)) {
            og.server = x->server;
            og.username = x->username;
            og.password = x->password;
            og.session = http;
        }
        std::string cache = o.guide_dir.empty() ? "" : o.guide_dir + "/epg_" + src->pid + ".xml";
        src->guide = std::make_unique<epg::XmltvGuide>(og, py_str(or_(pl.get("epg_url"), Json(""))), cache, http);
        c.xmltv = src->guide.get();
        if (o.slow_log) src->guide->note = o.slow_log;
    }
    if (src->saved) src->saved->keep_packed = true;
    if (src->saved && o.slow_log) src->saved->note = o.slow_log;
    if (src->saved && src->saved->has_copy()) {
        Source* raw = src.get();
        auto after = o.after_saved_refresh;
        src->renewer = src->saved->refresh_in_background(false, 3.0, [raw, after](int) {
            raw->catalog->warm_search(false);
            if (after) after(*raw->catalog);
        });
    }
    return src;
}

}  // namespace arm
