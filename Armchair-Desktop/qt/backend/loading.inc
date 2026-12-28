// Loading
// Part of class Backend (qt/backend.h): this file is included inside the class body, so it holds members, not a class of its own.

// ---- loading ----
// The pictures of the demo (demo/art): named by ARMCHAIR_DEMO_ART, else beside the program, else where the build was made from.
static std::string demo_art_dir() {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (const char* e = std::getenv("ARMCHAIR_DEMO_ART"); e && *e) return e;
    const fs::path exe = fs::path(QCoreApplication::applicationDirPath().toStdString());
    for (const fs::path& p : {exe / "demo" / "art", exe / ".." / "demo" / "art", exe / ".." / ".." / "demo" / "art"})
        if (fs::exists(p / "film_1.jpg", ec)) return fs::weakly_canonical(p, ec).string();
#ifdef ARM_DEMO_ART_DIR
    if (fs::exists(fs::path(ARM_DEMO_ART_DIR) / "film_1.jpg", ec)) return ARM_DEMO_ART_DIR;
#endif
    return "";
}
void begin_load(const std::string& playlist = "") {
    seq_++;
    const int open = ++open_seq_;
    section_ = "tv";
    sec_cats_.clear();
    emit sectionChanged();
    model.setRows({}, {});
    items.setRows({});
    set_status("Connecting...");
    Args a = args_;
    QtSettings* st = &store_;
    std::string cache_dir = app_dir();
    const std::string demo_art = a.demo ? demo_art_dir() : std::string();
    bool light = lightMode();
    auto http = http_factory_;
    std::string ua = user_agent();
    imp_on_ = false;
    imp_text_.clear();
    imp_frac_ = 0;
    imp_skip_ = false;
    work("cats", 0, [this, open, a, playlist, st, cache_dir, demo_art, light, http, ua](Payload& p) {
        auto t0 = std::chrono::steady_clock::now();
        OpenOptions o;
        o.demo = a.demo && playlist.empty();
        if (o.demo) o.demo_art = demo_art;
        o.server = playlist.empty() ? a.server : "";
        o.user = a.user;
        o.password = a.password;
        o.playlist = playlist.empty() ? a.playlist : playlist;
        o.user_agent = ua;
        o.cache_root = cache_dir + "/playlists";
        o.guide_dir = cache_dir;
        o.light = light;
        o.slow_log = [](const std::string& t) { log_line(t); };
        o.after_saved_refresh = [](const Catalog&) {
            log_line("memory after the lists were renewed and the search index built: " + mem_text());
            give_memory_back();
            log_line("memory after giving it back: " + mem_text());
        };
        o.deps.new_http = http;
        o.deps.settings = st;
#ifdef _WIN32
        o.deps.windows = true;
#endif
        std::shared_ptr<Source> src = open_source(*st, o);
        first_import(*src, open);
        p.source = src;
        p.name = src->name;
        log_line("memory after sign-in and first-time setup: " + mem_text());
        give_memory_back();
        log_line("memory after giving it back: " + mem_text());
        Catalog& c = *src->catalog;
        double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        char buf[64];
        std::snprintf(buf, sizeof buf, "%.1f", secs);
        log_line("connected to " + src->name + "; stream server: " +
                 (c.stream_note.empty() ? "same as the API address" : c.stream_note) + " (signed in after " + buf + "s)");
        Json cs = c.categories();
        for (const auto& x : cs.items()) p.cats.push_back(x);
    });
}
// A playlist with nothing saved yet has its lists, search index and guide fetched and kept now, with a progress screen.
void first_import(Source& src, int open) {
    if (!src.saved || src.saved->has_copy()) return;
    auto steps = src.saved->steps();
    size_t total = steps.size() + 2;
    auto dropped = [this, open] { return imp_skip_ || open != open_seq_; };
    auto say = [this, total, open](const std::string& text, size_t done) {
        post([this, text, done, total, open] {
            if (open != open_seq_) return;
            imp_text_ = text;
            imp_frac_ = std::min(1.0, static_cast<double>(done) / static_cast<double>(std::max<size_t>(1, total)));
            emit importChanged();
        });
    };
    if (open == open_seq_) imp_on_ = true;
    say("Getting " + src.name + "...", 0);
    try {
        src.saved->refresh(
            false,
            [&](int i, int, const std::string& label) {
                say(label.empty() ? std::string("Saving...") : "Fetching " + py_lower(label) + "...", static_cast<size_t>(i));
            },
            dropped);
        if (!dropped()) {
            say("Building the search index...", steps.size());
            try {
                src.catalog->warm_search(false);
            } catch (const std::exception& e) {
                log_line(std::string("first-time setup: Search index failed: ") + e.what());
            }
        }
        if (!dropped() && src.guide) {
            say("Fetching the TV guide...", steps.size() + 1);
            try {
                src.guide->ensure_loaded();
            } catch (const std::exception& e) {
                log_line(std::string("first-time setup: TV guide failed: ") + e.what());
            }
        }
    } catch (...) {
    }
    if (open == open_seq_) imp_on_ = false;
    post([this] { emit importChanged(); });
}
void trim_async() {
    workers_.run([] { give_memory_back(); });
}  // off the window's thread: trimming a big heap takes a moment
std::string user_agent() const {
    if (!args_.user_agent.empty()) return args_.user_agent;
    const prefs::Pairs& u = prefs::USER_AGENT_STRINGS;
    const std::string* v = prefs::find_in(u, pref("useragent"));
    return v ? *v : "";
}
void set_rows(std::vector<Json> rows) {
    const auto cat = catalog();
    favs_.clear();
    for (const auto& id : cat->favourite_ids()) favs_.insert(id.dump());
    if (logo_dir_ && logo_dir_->active())
        for (auto& r : rows) {
            Json c = r;
            c.set("icon", logo_dir_->pick(py_str(r.get("name")), py_str(or_(r.get("icon"), Json("")))));
            r = c;
        }
    auto own = prefs::parse_prefixes(ss_get("armchair/pref_cleannames", ""));
    if (!own.empty())
        for (auto& r : rows) {
            Json c = r;
            c.set("name", prefs::clean_with(py_str(r.get("name")), own));
            r = c;
        }
    bool own_order = is_fav_id(Json(cat_)) || cat_ == RECENT_ID;
    if (!own_order) rows = prefs::order_channels(rows, pref("sortby"), favs_, pref("favfirst") == "on");
    model.setRows(rows, favs_);
    set_status(std::to_string(rows.size()) + " channels");
}
void apply(const std::string& kind, int seq, Payload p) {
    guarded("apply", [&] {
        pending_ = std::max(0, pending_ - 1);
        emit loadingChanged();
        if (kind == "error") {
            set_status(p.text + (seq == 0 ? "   (Settings: change the playlist)" : ""), true);
            std::fprintf(stderr, "%s\n", p.text.c_str());
        } else if (kind == "setup") {
            set_status(p.text);
            emit setupNeeded(qs(p.text));
        } else if (kind == "cats")
            on_cats(std::move(p));
        else if (kind == "reloaded") {
            emit toast("Playlist renewed");
            leave_source();
            begin_load();
        } else if (kind == "chans" && seq == seq_)
            set_rows(std::move(p.rows));
        else if (kind == "section" && p.name == section_)
            on_section(std::move(p));
        else if (kind == "items" && seq == seq_)
            on_items(std::move(p));
        else if (kind == "detail")
            on_detail(std::move(p));
        else if (kind == "episodes" && py_eq(p.obj.get("id"), series_id_))
            on_episodes(std::move(p));
    });
}
void on_section(Payload p) {
    bool none = p.cats.size() <= 3;           // only the built-in rows came back
    if (!none) sec_cats_[section_] = p.cats;  // an empty answer is never kept: the next visit asks again
    cats_ = with_rec(p.cats, section_);
    initial_ = lead(cats_);
    emit categoriesChanged();
    if (none) {
        std::string t = REFUSED_TEXT;
        const std::string a = "Your provider refused the request (460).";
        if (t.compare(0, a.size(), a) == 0)
            t = "The provider sent no groups. It may have refused the request (460)." + t.substr(a.size());
        set_status(t, true);
    } else
        set_status(std::to_string(cats_.size()) + " categories");
}
void on_items(Payload p) {
    const size_t n = p.list.rows.size();
    workers_.run([old = items.setRows(std::move(p.list))] {});
    if (n == 0) {  // nothing selected: no leftover artwork or text
        if (vod_cat_ != FAV_ID && vod_cat_ != CONT_ID && vod_cat_ != REC_ID)
            log_line("empty list: " +
                     (catalog() && !catalog()->last_empty_note().empty() ? catalog()->last_empty_note() : std::string("no reason given")));
        detail_id_.clear();
        detail_raw_ = Json::object();
        publish_detail();
    }
    set_status(vod_cat_ == REC_ID && n == 0 ? rec_empty_text()
                                                  : std::to_string(n) + (section_ == "movies" ? " movies" : " series"));
}
void on_detail(Payload p) {
    Json got = p.obj;
    if (got.is_object() && got.find("_keys")) {
        log_line("film info: no picture, sound or bitrate from the provider; it sent " + py_str(got.get("_keys")));
        got.erase("_keys");
    }
    detail_cache_[p.name] = got;
    if (p.name == detail_id_) {
        const Json g = got;
        for (const auto& kv : g.members()) detail_raw_.set(kv.first, kv.second);
        publish_detail();
    }
}
void on_episodes(Payload p) {
    series_trailer_raw_ = py_str(or_(p.obj.get("trailer"), Json("")));
    std::vector<Json> eps = mark_episodes(tidy_episode_titles(p.obj.get("eps")), p.obj.get("id"));
    // a provider that sends no description for an episode: show the series' own instead of an empty space
    std::string plot = series_item_.is_object() && series_item_.get("plot").truthy() ? py_str(series_item_.get("plot")) : "";
    if (!plot.empty())
        for (auto& e : eps)
            if (!e.get("plot").truthy()) {
                Json c = e;
                c.set("plot", Json(plot));
                e = c;
            }
    eps_ = eps;
    set_status(std::to_string(eps_.size()) + " episodes");
    emit episodesReady(qs(vod_name(series_)), to_list(eps_));
}
// Opens `next` in place of the playlist in use. The old one stops asking its provider and is taken apart by a worker, because
// that waits for its own threads.
void set_source(std::shared_ptr<Source> next) {
    src_gen_++;
    totals_timer_.stop();
    if (source_) {
        if (source_->made) source_->made->http->cancel();
        workers_.run([source = std::move(source_), epg = std::move(fetcher_), week = std::move(week_fetcher_),
                      meta = std::move(meta_f_)] {});
    }
    source_ = std::move(next);
}
void on_cats(Payload p) {
    set_source(std::move(p.source));
    catalog()->live_fmt = pref("livefmt");
    catalog()->show_recent = recentRow();
    apply_epg_shift();
    sec_cats_["tv"] = p.cats;
    cats_ = p.cats;
    guide_policy();
    initial_ = catalog()->initial_category(static_cast<int>(cats_.size()));
    const auto cat = catalog();
    const int gen = src_gen_;
    fetcher_ = std::make_unique<EpgFetcher<std::string, Json>>(
        [cat](const std::string& sid) { return cat->now_next(*Json::parse(sid)); },
        [this, gen](const std::string& sid, const Json& info) {
            post([this, gen, sid, info] {
                if (gen == src_gen_) on_epg(sid, info);
            });
        });
    (void)initial_category_();  // opens the group left open last time now, so the list is drawn with it already open
    week_asked_.clear();
    week_fetcher_ = std::make_unique<EpgFetcher<std::string, Json>>(
        [cat](const std::string& ch) { return cat->week_progs(*Json::parse(ch)); },
        [this, gen](const std::string& ch, const Json& info) {
            post([this, gen, sid = Json::parse(ch)->get("id").dump(), info] {
                if (gen == src_gen_) on_week(sid, info);
            });
        },
        2);
    emit rowsChanged();
    emit categoriesChanged();
    set_status(p.name + ": " + std::to_string(cats_.size() > 2 ? cats_.size() - 2 : 0) + " categories");
    warm_counts();
    warm_totals();
    resume_on_start();
    trim_async();
}
// "Play the last channel on start": once, when the app opens
void resume_on_start() {
    if (resumed_ || pref("resumelast") != "on") return;
    resumed_ = true;
    Json ch;
    try {
        if (!private_) ch = catalog()->last_played();
    } catch (const std::exception&) {
        ch = Json();
    }
    if (!ch.is_object() || ch.get("vod").truthy()) return;
    log_line("starting the last channel: '" + py_str(ch.get("name")) + "'");
    play(ch, {ch}, 0, "");
}
// how many channels, films and shows the playlist holds, counted last and gently in the background, and kept
std::atomic<int> src_gen_{0};   // goes up when another playlist is opened
std::atomic<int> open_seq_{0};  // goes up when another playlist is chosen: only the last one chosen is opened
QTimer totals_timer_;
int totals_waits_ = 0;
void warm_totals() {
    totals_waits_ = 0;
    totals_timer_.start(45000);
}
void count_totals() {
    if (playing_ && totals_waits_++ < 30) {  // not while something is playing
        totals_timer_.start(10000);
        return;
    }
    std::shared_ptr<Source> src = source_;
    std::string pid = src ? src->pid : "";
    if (!src || pid.empty()) return;
    int gen = src_gen_;
    workers_.run([this, src, pid, gen] {
        Json got;
        try {
            got = src->catalog->totals();
        } catch (const std::exception& e) {
            log_line(std::string("totals failed: ") + e.what());
            return;
        }
        if (!got.is_object() || gen != src_gen_.load()) return;
        post([this, pid, got, gen] {
            if (gen != src_gen_.load()) return;
            std::string key = "armchair/totals_" + pid;
            bool first = ss_get(key, "").empty();
            auto n = [&](const char* k) { return static_cast<long long>(got.get(k).number()); };
            store_.set(key, std::to_string(n("live")) + "," + std::to_string(n("movies")) + "," + std::to_string(n("shows")));
            store_.sync();
            if (first) {
                std::string d = prefs::describe_totals(n("live"), n("movies"), n("shows"));
                size_t at;
                while ((at = d.find("  \xE2\x80\xA2  ")) != std::string::npos) d.replace(at, 7, ", ");
                emit toast(qs("Found " + d));
            }
            bump();
        });
    });
}
void warm_counts() {
    const auto cat = catalog();
    const int gen = src_gen_;
    workers_.run([this, cat, gen] {
        Json counts;
        try {
            counts = cat->live_counts();
        } catch (const std::exception& e) {
            log_line(std::string("channel counts failed: ") + e.what());
            return;
        }
        post([this, gen, counts] {
            if (gen != src_gen_) return;
            counts_.clear();
            const Json c = counts;
            for (const auto& kv : c.members()) counts_[kv.first] = static_cast<long long>(kv.second.number());
            emit rowsWillChange();
            emit rowsChanged();
            emit logosChanged();
        });
    });
}
void on_epg(const std::string& sid, const Json& info) {
    model.setEpg(*Json::parse(sid), info);
    if (cur_ && cur_->get("id").dump() == sid) {
        emit playerChanged();
        if (osd_pending_) {
            osd_pending_ = false;
            player_->osd(info_text(*cur_));
        }
    }
}
void on_week(const std::string& sid, const Json& info) {
    std::vector<Json> progs;
    const Json p = info.is_object() ? info.get("progs") : Json::array();
    if (p.is_array())
        for (const auto& x : p.items()) progs.push_back(x);
    model.setWeek(*Json::parse(sid), progs);
}
