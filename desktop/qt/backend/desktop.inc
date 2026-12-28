// Desktop integration: refresh-rate matching, keep-awake, the GPU monitor, autostart, the window icon, trailers
// Part of class Backend (qt/backend.h): this file is included inside the class body, so it holds members, not a class of its own.

// ---- stage 29: refresh-rate matching, keep-awake, the GPU monitor, autostart, the window icon, trailers ----
std::shared_ptr<afr::FrameRate> afr_;
double afr_pending_ = 0, afr_fps_ = 0, fps_est_ = 0, gpu_said_ = 0;
bool ui_full_ = false;
std::atomic<double> screen_until_{0};
QTimer screen_tick_timer_;
std::vector<std::pair<double, long long>> fps_samples_;
std::unique_ptr<KeepAwake> awake_;
gpu::GpuMonitor gpu_;
std::string icon_name_;
// trailers
bool trailer_on_ = false, trailer_next_ = false, trailer_busy_ = false;
std::string trailer_error_, trailer_raw_, trailer_audio_;
std::map<std::string, std::string> trailer_headers_;
std::optional<std::pair<std::string, std::string>> trailer_retry_;

static afr::RunResult run_cmd(const std::vector<std::string>& cmd, int timeout) {  // blocking, on the calling (worker) thread
    if (cmd.empty()) return {1, ""};
    QProcess p;
    QStringList args;
    for (size_t i = 1; i < cmd.size(); i++) args << QString::fromStdString(cmd[i]);
    p.start(QString::fromStdString(cmd[0]), args);
    if (!p.waitForStarted(3000)) return {1, ""};
    if (!p.waitForFinished(timeout * 1000)) {
        p.kill();
        p.waitForFinished(1000);
        return {1, ""};
    }
    return {p.exitStatus() == QProcess::NormalExit ? p.exitCode() : 1, std::string(p.readAllStandardOutput().constData())};
}
static std::map<std::string, std::string> env_map() {
    std::map<std::string, std::string> m;
    const QProcessEnvironment e = QProcessEnvironment::systemEnvironment();
    for (const QString& k : e.keys()) m[k.toStdString()] = e.value(k).toStdString();
    return m;
}
void init_system() {
    afr_ = std::make_shared<afr::FrameRate>(
        env_map(), [](const std::string& t) { return gpu::on_path(t); },
        [](const std::vector<std::string>& c, int t) { return run_cmd(c, t); },
        [this](const std::string& v) {  // may be called from a worker: the settings are only touched on the window thread
            if (QThread::currentThread() == thread()) {
                store_.set("armchair/afr_undo", v);
                store_.sync();
            } else
                post([this, v] {
                    store_.set("armchair/afr_undo", v);
                    store_.sync();
                });
        });
    std::string saved = ss_get("armchair/afr_undo", "");
    if (!saved.empty())
        workers_.run([a = afr_, saved] { a->restore_saved(saved); });  // the last run ended with the screen switched
    screen_tick_timer_.setInterval(1000);
    connect(&screen_tick_timer_, &QTimer::timeout, this, [this] {
        if (mono() >= screen_until_) screen_tick_timer_.stop();
        emit playerChanged();
    });
    const char* no = std::getenv("ARMCHAIR_NO_INHIBIT");
    awake_ = std::make_unique<KeepAwake>([](const std::string& t) { log_line(t); }, !(no && *no));
    if (pref("keepawake") == "on") awake_->set(true);  // the desktop is asked not to blank the screen while the app is open
    if (diagnostics()) {
        gpu_.start();
        start_hitch_watch();
    }  // debug mode only: they run all the time
}
void stop_system() {
    hitch_stop_ = true;
    if (hitch_thread_.joinable()) hitch_thread_.join();
    beat_timer_.stop();
    gpu_.stop();
    awake_.reset();
}

// match the screen to the video (Settings > Picture > Match refresh rate)
void match_rate(double fps) {
    if (pref("afr") != "on" || fps < 10 || !afr_ || !afr_->available()) return;
    if (args_.embedded && !ui_full_) {
        afr_pending_ = fps;
        return;
    }  // only a channel shown full screen is worth a mode change
    afr_pending_ = 0;
    if (fps == afr_fps_) return;
    afr_fps_ = fps;
    screen_until_ = mono() + 15;  // until the thread says
    screen_tick_timer_.start();
    emit playerChanged();
    int delay = 0;
    try {
        delay = std::stoi(pref("afrdelay"));
    } catch (...) {
    }
    log_line("frame rate " + afr::fmt_g(fps) + ": switching" +
             (delay > 0 ? " after " + std::to_string(delay) + " s" : std::string(" now")));
    auto change = [this, fps, a = afr_] {
        std::string msg = a->apply(fps);
        if (msg.empty())
            log_line("frame rate " + afr::fmt_g(fps) +
                     ": nothing changed (no better mode, already on it, or the switch was refused)");
        screen_until_ = mono() + 4;  // the picture and the TV need a moment to settle after a switch
        post([this, fps, msg] {
            fps_samples_.clear();
            if (!msg.empty()) {
                log_line("frame rate " + afr::fmt_g(fps) + ": " + msg);
                emit toast(qs(msg));
            }
        });
    };
    QTimer::singleShot(delay * 1000, this, [this, change] { workers_.run(change); });
}
void screen_back() {
    afr_fps_ = 0;
    if (afr_ && afr_->undo)
        workers_.run([a = afr_] {
            std::string m = a->restore();
            log_line(m.empty() ? "screen" : m);
        });
}
// the video's frame rate, for streams that state none: counts the pictures mpv asked for while the picture's own clock moved on
double measure_fps() {
    double pos = pos_;
    long long asked = mpv_video_state().asked.load();
    auto& s = fps_samples_;
    if (!s.empty() && (pos < s.back().first || pos - s.back().first > 3 || asked < s.back().second))
        s.clear();  // a seek, a new stream, or a long gap
    if (s.empty() || pos != s.back().first) s.push_back({pos, asked});
    while (s.size() > 2 && pos - s[1].first >= 2) s.erase(s.begin());
    double dpos = pos - s[0].first;
    if (dpos < 2) return 0.0;
    double r = static_cast<double>(asked - s[0].second) / dpos;
    return r > 10 ? r : 0.0;
}

// start with the desktop (Settings > System > Start with the computer)
static std::string autostart_file() {
    const char* x = std::getenv("XDG_CONFIG_HOME");
    return (x && *x ? std::string(x) : home_dir() + "/.config") + "/autostart/armchairiptv.desktop";
}
#ifdef _WIN32
// Windows starts what is listed under HKEY_CURRENT_USER\...\Run when the user signs in
static QSettings& run_key() {
    static QSettings k("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run", QSettings::NativeFormat);
    return k;
}
bool autostart_on() const {
    return run_key().contains("ArmchairIPTV");
}
void set_autostart(bool on) {
    if (!on) {
        run_key().remove("ArmchairIPTV");
        return;
    }
    run_key().setValue("ArmchairIPTV", "\"" + QDir::toNativeSeparators(QCoreApplication::applicationFilePath()) + "\"");
}
#else
bool autostart_on() const {
    std::error_code ec;
    return std::filesystem::exists(autostart_file(), ec);
}
void set_autostart(bool on) {
    std::filesystem::path f = autostart_file();
    std::error_code ec;
    if (!on) {
        std::filesystem::remove(f, ec);
        return;
    }
    const char* image = std::getenv("APPIMAGE");
    std::string cmd = "\"" + (image && *image ? std::string(image) : ss(QCoreApplication::applicationFilePath())) + "\"";
    std::filesystem::create_directories(f.parent_path(), ec);
    std::ofstream o(f, std::ios::binary);
    if (!o) {
        emit toast("Could not change it: " + qs(ec ? ec.message() : std::string("the file cannot be written")));
        return;
    }
    o << "[Desktop Entry]\nType=Application\nName=ArmchairIPTV\nExec=" << cmd
      << "\nTerminal=false\nX-GNOME-Autostart-enabled=true\n";
}
#endif

// YouTube sign-in for yt-dlp: (its arguments, mpv's form of them, a name)
struct YtLogin {
    std::vector<std::string> args;
    std::string raw, name;
};
YtLogin ytdl_login() const {
    std::string mode = pref("ytlogin");
    if (mode == "file") {
        std::string path = app_dir() + "/youtube-cookies.txt";
        return {{"--cookies", path}, "cookies=" + path, "the cookies file"};
    }
    if (mode == "firefox" || mode == "chromium" || mode == "chrome" || mode == "brave")
        return {{"--cookies-from-browser", mode}, "cookies-from-browser=" + mode, trailer::capitalise(mode)};
    return {};
}
void set_trailer_error(const std::string& t) {
    if (trailer_error_ != t) {
        trailer_error_ = t;
        emit playerChanged();
    }
}
void set_trailer_busy(bool on) {
    if (trailer_busy_ != on) {
        trailer_busy_ = on;
        emit playerChanged();
    }
}
// a film's or show's trailer, played in the app's own player. A YouTube one is checked with yt-dlp first, so a refusal is said on
// the screen with its reason
void play_trailer(const std::string& url) {
    bool search = url.compare(0, 9, "ytsearch:") == 0;
    std::string low = trailer::lower_ascii(url);
    if (!(search || low.compare(0, 7, "http://") == 0 || low.compare(0, 8, "https://") == 0) || trailer_busy_) return;
    set_trailer_error("");
    set_trailer_busy(true);
    if (!search && low.find("youtube") == std::string::npos && low.find("youtu.be") == std::string::npos) {
        on_trailer_checked(url, "", "");
        return;
    }  // an ordinary video address
    std::string ytdl;
    for (const char* t : {"yt-dlp", "youtube-dl"})
        if (gpu::on_path(t)) {
            ytdl = t;
            break;
        }
    if (ytdl.empty()) {
        log_line("trailer: " + url + "; yt-dlp not found");
        emit toast("Trailers from YouTube need yt-dlp installed");
        set_trailer_error("Trailers from YouTube need yt-dlp installed");
        set_trailer_busy(false);
        return;
    }
    YtLogin login = ytdl_login();
    log_line("trailer: checking " + url + " with " + ytdl + (login.name.empty() ? "" : " and " + login.name + "'s login"));
    std::string target = search ? "ytsearch1:" + url.substr(9) : url;
    workers_.run([this, url, target, ytdl, login] {
        QProcessEnvironment env =
            QProcessEnvironment::systemEnvironment();  // what an AppImage or Qt sets for itself would confuse yt-dlp's own Python
        for (const char* k : {"LD_LIBRARY_PATH", "LD_PRELOAD", "PYTHONHOME", "PYTHONPATH", "PYTHONNOUSERSITE", "APPDIR",
                              "APPIMAGE", "ARGV0", "OWD"})
            env.remove(k);
        for (const QString& k : env.keys())
            if (k.startsWith("QT_") || k.startsWith("QML")) env.remove(k);
        const QString app = qEnvironmentVariable("APPDIR");
        if (!app.isEmpty()) {
            QStringList keep;
            for (const QString& p : env.value("PATH").split(':'))
                if (!p.isEmpty() && !p.startsWith(app)) keep << p;
            env.insert("PATH", keep.join(':'));
        }
        std::string why, streams;
        QProcess p;
        p.setProcessEnvironment(env);
        QStringList args{"--dump-single-json", "--no-warnings", "--no-playlist", "-f", "bestvideo[height<=1080]+bestaudio/best"};
        for (const auto& a : login.args) args << QString::fromStdString(a);
        args << QString::fromStdString(target);
        p.start(QString::fromStdString(ytdl), args);
        p.closeWriteChannel();
        auto finished = [&] {  // in short waits, so closing the app is not held up
            for (int waited = 0; waited < 40000 && !shutting_down_; waited += 200)
                if (p.waitForFinished(200) || p.state() == QProcess::NotRunning) return true;
            return false;
        };
        if (!p.waitForStarted(5000)) {
            log_line("trailer: check failed: could not start " + ytdl);
            why = "Could not check the trailer";
        } else if (!finished()) {
            p.kill();
            p.waitForFinished(2000);
            why = "YouTube took too long to answer";
        } else {
            std::string out = QString::fromUtf8(p.readAllStandardOutput()).toStdString(),
                        err = QString::fromUtf8(p.readAllStandardError()).toStdString();
            if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0 || trailer_blank(out)) {
                std::string said = err.empty() ? out : err;
                std::string tail = said.size() > 400 ? said.substr(said.size() - 400) : said;
                log_line("trailer: yt-dlp said '" + tail + "'");
                why = trailer::reason(said, login.name);
            } else
                streams = trailer::streams(out);
        }
        post([this, url, why, streams] { on_trailer_checked(url, why, streams); });
    });
}
static bool trailer_blank(const std::string& s) {
    return s.find_first_not_of(" \t\r\n\f\v") == std::string::npos;
}
void on_trailer_checked(const std::string& url, const std::string& why, const std::string& streams) {
    guarded("trailer", [&] { play_checked_trailer(url, why, streams); });
    set_trailer_busy(false);
}
void play_checked_trailer(const std::string& url, const std::string& why, const std::string& streams) {
    if (!why.empty()) {
        log_line("trailer: not played: " + why);
        emit toast(qs(why));
        set_trailer_error(why);
        return;
    }
    trailer_next_ = true;
    // yt-dlp has already found the streams (the slow part): play those, with the headers YouTube wants; if YouTube refuses them
    // anyway (403), on_failed falls back to letting mpv ask yt-dlp itself
    YtLogin login = ytdl_login();
    std::string again = url.compare(0, 9, "ytsearch:") == 0 ? "ytdl://ytsearch1:" + url.substr(9) : url;
    Json found = Json::object();
    if (!streams.empty()) {
        auto j = Json::parse(streams);
        if (j && j->is_object()) found = *j;
    }
    const Json urls = found.get("urls");
    if (urls.is_array() && urls.size() > 0) {
        trailer_retry_ = std::make_pair(again, login.raw);
        trailer_audio_ = urls.size() > 1 ? py_str(urls.at(1)) : "";
        trailer_headers_.clear();
        const Json hd = found.get("headers");
        if (hd.is_object())
            for (const auto& kv : hd.members()) trailer_headers_[kv.first] = py_str(kv.second);
        start_url(py_str(urls.at(0)), "Trailer", true);
    } else {
        trailer_raw_ = login.raw;
        start_url(again, "Trailer", true);
    }
}
// mpv gave up on a trailer: false when it was not one (or the retry took over)
bool trailer_failed(const std::string& message) {
    auto retry = trailer_retry_;
    trailer_retry_.reset();
    if (retry && trailer_on_) {  // YouTube refused the streams yt-dlp found: let mpv ask for itself
        log_line("trailer: the streams were refused (" + cp_prefix(message, 120) + "); trying through mpv's own yt-dlp");
        trailer_next_ = true;
        trailer_raw_ = retry->second;
        start_url(retry->first, "Trailer", true);
        return true;
    }
    if (trailer_on_) {  // a trailer that would not play: say why, and go back to the list
        std::string why = trailer::reason(message, ytdl_login().name);
        log_line("trailer: not played: " + why + " (" + cp_prefix(message, 200) + ")");
        emit toast(qs(why));
        set_trailer_error(why);
        stopPlayback();
        return true;
    }
    return false;
}

void remember_resume(bool force = false) {
    if (!(playing_ && vod_ && !last_url_.empty()) || trailer_on_ || catchup_)
        return;  // a catch-up programme or a trailer has no resume point
    bool web = last_url_.compare(0, 5, "http:") == 0 || last_url_.compare(0, 6, "https:") == 0;
    if (play_private_ && web) return;  // started in private viewing: never kept
    double now = mono();
    if (!force && now - resume_at_ < 10.0) return;
    resume_at_ = now;
    static const std::regex se(R"(S\d\d?E\d\d?)");
    std::string kind = !web ? "recording" : std::regex_search(last_title_, se) ? "episode" : "movie";
    resume_store().update(last_url_, last_title_, kind, pos_, dur_, wall_now());
    note_continue(pos_, dur_);
    note_show(pos_, dur_);
    note_taste(pos_, dur_, force);
}

// Whoever holds the answer keeps the whole playlist: a worker still using it is safe when another one is opened.
std::shared_ptr<Catalog> catalog() const {
    return source_ ? std::shared_ptr<Catalog>(source_, source_->catalog.get()) : nullptr;
}
std::string ss_get(const std::string& k, const std::string& d) const {
    return store_.get(k, d);
}
static std::string ss_of(const QVariant& v) {
    return from_variant(v).dump();
}
static QVariantList to_list(const std::vector<Json>& v) {
    QVariantList l;
    for (const auto& j : v) l.push_back(to_variant(j));
    return l;
}

template <class F> void guarded(const char* where, F&& f) {
    try {
        f();
    } catch (const std::exception& e) {
        report(where, e.what());
    } catch (...) {
        report(where, "unknown error");
    }
}
// Hands a worker's answer to the window thread. ~Backend joins the workers, so `this` outlives every call.
template <class F> void post(F&& f) {
    QMetaObject::invokeMethod(this, std::forward<F>(f), Qt::QueuedConnection);
}
void set_status(const std::string& text, bool problem = false) {
    status_ = text;
    problem_ = problem ? text : "";
    emit statusChanged();
}

// _work: a worker that builds a Payload; what it throws becomes an "error" (or "setup") answer. A list or film nobody waits
// for any more is not fetched, and an answer from a playlist that was closed is dropped.
template <class F> void work(const std::string& kind, int seq, F fn) {
    pending_++;
    emit loadingChanged();
    const int gen = src_gen_, open = open_seq_;
    const std::string sort = vod_cat_ == CONT_ID ? "" : vod_sort_;
    const bool imdb_sort = sort == "rating" && pref("imdb") == "on" && imdb::Ratings(imdb_file()).have();  // sort by IMDb's rating, not the provider's
    const std::string ir = imdb_file(), it = imdb_titles_file(), is = imdb_saved_file();
    (kind == "detail" ? detail_workers_ : kind == "cats" ? open_workers_ : workers_).run([this, kind, seq, gen, open, sort, imdb_sort, ir, it, is, fn]() mutable {
        Payload p;
        std::string k = kind;
        try {
            const bool stale = kind == "cats" ? open != open_seq_ : kind == "detail" ? seq != detail_seq_ : (kind == "chans" || kind == "items") && seq != seq_;
            if (stale)
                k = "stale";
            else {
                fn(p);
                if (kind == "items") {
                    if (imdb_sort) imdb_prerate(p.rows, ir, it, is);
                    p.list = item_list(std::move(p.rows), p.favids, sort, imdb_sort);
                }
            }
        } catch (const NoPlaylists& e) {
            k = "setup";
            p.text = e.what();
        } catch (const std::exception& e) {
            k = "error";
            p.text = describe_error(e);
        }
        const bool opening = kind == "cats";
        post([this, k, seq, gen, open, opening, p = std::move(p)]() mutable {
            const bool late = opening ? open != open_seq_ : gen != src_gen_;
            // Taking a playlist apart waits for its threads, so a worker does it.
            if (late && p.source) workers_.run([source = std::move(p.source)] {});
            apply(late ? "stale" : k, seq, std::move(p));
        });
    });
}
