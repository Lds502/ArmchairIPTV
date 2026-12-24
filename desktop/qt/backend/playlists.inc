// Favourites and playlists (internals)
// Part of class Backend (qt/backend.h): this file is included inside the class body, so it holds members, not a class of its own.

// ---- favourites and playlists internals ----
bool toggle_fav(const Json& ch) {
    Catalog* c = catalog();
    if (!c) return false;
    bool on = c->toggle_favourite(ch);
    std::string key = ch.get("id").dump();
    if (on)
        favs_.insert(key);
    else
        favs_.erase(key);
    model.setFav(ch.get("id"), on);
    std::string msg = std::string(on ? "Added to" : "Removed from") + " favourites: " + py_str(ch.get("name"));
    set_status(msg);
    emit toast(qs(msg));
    return on;
}
void toggle_playing() {
    if (vod_ || !cur_) return;
    Json c = *cur_;
    bool on = toggle_fav(c);
    player_->osd(on ? "\xE2\x98\x85 Added to favourites" : "Removed from favourites", 2000);
}
void leave_source() {
    remember_resume(true);
    vod_cat_.clear();
    eps_.clear();
    series_item_ = Json();
    player_->stop();
    playing_ = false;
    cur_.reset();
    prev_.reset();
    history_timer_.stop();
    stall_timer_.stop();
    emit playerChanged();
}
// The sign-in form's answer: check that it works, keep it, load it. `pid` empty = a new playlist.
void check_and_keep(const std::string& pid, const std::string& kind, const std::string& server, const std::string& user,
                    const std::string& password, const std::string& name, const std::string& mac, const std::string& epg,
                    const std::string& refresh) {
    Json pl;
    try {
        pl = build_playlist(server, user, password, name, kind, mac, epg, refresh);
    } catch (const SourceError& e) {
        emit setupResult(false, qs(e.what()));
        return;
    }
    QtSettings* st = &store_;
    auto http = http_factory_;
    std::string ua = user_agent();
    bool update = !pid.empty();
    std::string pw1 = password, pw2 = py_str(pl.get("password"));
    run_async([this, st, http, ua, pl, pid, update, pw1, pw2, alive = alive_] {
        std::string err, id;
        try {
            ClientDeps d;
            d.new_http = http;
            d.settings = st;
            Json chk = pl;
            chk.set("id", "check");
            auto made = make_client(chk, d);
            if (!ua.empty()) made->http->apply_session(ua, {}, "");
            made->client->authenticate();
            if (update) {
                update_playlist(*st, pid, pl);
                id = pid;
            } else
                id = py_str(save_playlist(*st, pl).get("id"));
        } catch (const std::exception& e) {
            err = describe_error(e);
            for (const std::string* sec : {&pw1, &pw2})
                if (!sec->empty())
                    for (size_t at = err.find(*sec); at != std::string::npos; at = err.find(*sec, at + 3))
                        err.replace(at, sec->size(), "***");
            err = "Couldn't sign in: " + err;
        }
        post(alive, [this, err, id, update] {
            if (!err.empty()) {
                emit setupResult(false, qs(err));
                return;
            }
            emit setupResult(true, "");
            emit playlistsChanged();
            bool active = false;
            for (const auto& r : playlist_rows(store_))
                if (py_str(r.get("id")) == id && r.get("active").truthy()) active = true;
            if (!update || active) {
                leave_source();
                begin_load(id);
            }
        });
    });
}
