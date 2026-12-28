// Playback state: what is playing, pausing, seeking, stalls and ending
// Part of class Backend (qt/backend.h): this file is included inside the class body, so it holds members, not a class of its own.

// ---- playback state ----
static constexpr int STALL_SECS = 20;
static constexpr double BUFFER_AFTER = 1.0;    // seconds without the picture moving on
static constexpr int HISTORY_AFTER_MS = 5000;  // a channel zapped past is not "watched"
std::unique_ptr<Player> player_;
std::optional<Json> cur_, prev_;
std::vector<Json> zap_rows_;
int zap_idx_ = -1;
std::string zap_cat_;
bool playing_ = false, paused_ = false, buffering_ = false, vod_ = false, got_frame_ = false, reported_ = false,
     player_idle_ = true, osd_pending_ = false;
std::string title_, now_;
double pos_ = 0, dur_ = 0, fps_ = 0, stall_t0_ = 0;
double last_pos_ = 0;  // the last place mpv reported for this file: its time-pos is gone once the file has ended
int stalls_ = 0;
double pos_at_ = 0;
Json video_, audio_;
std::string hw_;
QVariantList badges_;
NumberEntry number_;
QTimer hw_retry_timer_;
bool hw_retried_ = false;
QTimer start_trace_;
int start_ticks_ = 0;  // twice a second for the first 8 s of a play: what mpv is doing (see start_line)
QTimer mem_timer_, idle_timer_, trim_timer_, digit_timer_, stall_timer_, buffer_timer_;
static double mono() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
std::vector<Json> rows_of_model() const {
    std::vector<Json> v;
    for (int i = 0; i < model.rows().row_count(); i++) v.push_back(*model.rows().row(i));
    return v;
}

void setup_player() {
    player_ = std::make_unique<Player>(user_agent(), args_.embedded, this);
    Player* p = player_.get();
    p->set_decoder(pref("decoder"));
    p->set_options(prefs::mpv_options(all_prefs()));
    connect(p, &Player::prop, this,
            [this](const QString& n, const QVariant& v) { guarded("prop", [&] { on_prop(ss(n), from_variant(v)); }); });
    connect(p, &Player::zap, this, [this](int d) { guarded("zap", [&] { zap_by(d); }); });
    connect(p, &Player::last, this, [this] { playLast(); });
    connect(p, &Player::toggleFav, this, [this] { guarded("fav", [&] { toggle_playing(); }); });
    connect(p, &Player::info, this, [this] { guarded("info", [&] { show_info(); }); });
    connect(p, &Player::enter, this, [this] { guarded("enter", [&] { on_enter(); }); });
    connect(p, &Player::digit, this, [this](const QString& d) { guarded("digit", [&] { on_digit(ss(d)); }); });
    connect(p, &Player::started, this, [this](double secs) {
        got_frame_ = true;
        emit frameChanged();
        stall_timer_.stop();
        char b[32];
        std::snprintf(b, sizeof b, "%.1f", secs);
        set_status(now_ + " - first frame in " + b + "s");
        show_info();
    });
    connect(p, &Player::idle, this, [this](bool on) {
        player_idle_ = on;
        if (on) {
            idle_timer_.start();
            trim_timer_.start();
        } else {
            idle_timer_.stop();
            trim_timer_.stop();
        }  // a zap passes through idle briefly
    });
    connect(p, &Player::failed, this, [this](const QString& why) { guarded("failed", [&] { on_failed(ss(why)); }); });
    auto once = [this](QTimer& t, int ms, auto slot) {
        t.setSingleShot(true);
        t.setInterval(ms);
        connect(&t, &QTimer::timeout, this, slot);
    };
    once(idle_timer_, 500, [this] { guarded("ended", [&] { maybe_ended(); }); });
    once(trim_timer_, 8000,
         [this] { trim_async(); });  // a few seconds after the player goes idle: memory goes back to the system
    once(totals_timer_, 45000, [this] { count_totals(); });
    once(history_timer_, HISTORY_AFTER_MS, [this] {
        guarded("history", [&] {
            if (cur_ && playing_ && catalog() && !vod_) catalog()->record_play(*cur_);
        });
    });
    start_trace_.setInterval(500);
    connect(&start_trace_, &QTimer::timeout, this, [this] {
        guarded("start trace", [&] {
            if (!playing_ || !player_ || ++start_ticks_ > 16) {
                start_trace_.stop();
                return;
            }
            log_line(start_line(start_ticks_));
        });
    });
    once(hw_retry_timer_, 1500, [this] {
        if (hw_ == "no" && playing_ && player_ && player_->retry_hwdec())
            log_line("decoder: software after the start; asking mpv to try the hardware again");
    });
    once(digit_timer_, 1500, [this] { guarded("digits", [&] { commit_digits(); }); });
    once(stall_timer_, STALL_SECS * 1000, [this] { guarded("stalled", [&] { stalled(); }); });
    jump_timer_.setSingleShot(true);
    imdb_flush_.setSingleShot(true);
    imdb_flush_.setInterval(250);  // the ratings found meanwhile reach the grid together
    connect(&imdb_flush_, &QTimer::timeout, this, [this] { items.ratingsChanged(); });
    jump_timer_.setInterval(400);
    connect(&jump_timer_, &QTimer::timeout, this, [this] { guarded("jump", [&] { flush_jump(); }); });
    delay_timer_.setInterval(1000);
    connect(&delay_timer_, &QTimer::timeout, this, [this] { emit tickChanged(); });
    buffer_timer_.setInterval(400);
    connect(&buffer_timer_, &QTimer::timeout, this, [this] { guarded("buffering", [&] { watch_buffering(); }); });
    buffer_timer_.start();
    mem_timer_.setInterval(20000);
    connect(&mem_timer_, &QTimer::timeout, this, [this] {
        // Off the window thread, and no trimming while a video plays: reading the memory figures and glibc's trim both take locks
        // the window thread needs (the log showed a 150 to 200 ms hitch right after every one of these, once every 20 s, with 2
        // late frames in a playing video).
        const bool playing = playing_, say = diagnostics();
        if (playing && !say) return;  // nothing to do while a video plays unless the figures are wanted
        workers_.run([playing, say] {
            if (say) log_line("memory: " + mem_text() + (playing ? " (playing)" : " (idle)"));
            if (!playing) give_memory_back();
        });
    });
    mem_timer_.start();
    pos_at_ = mono();
}
std::mutex info_mx_;
std::string info_dump_;
double info_at_ = 0;
std::atomic<bool> info_busy_{false};  // the info tab's numbers, read off the window thread
bool surround_done_ = false;
int rep_log_ = 0;
int early_ticks_ = 4;
void pick_surround() {  // "Pick the surround track": once per stream, when its tracks are known
    if (surround_done_ || pref("surround") != "on") return;
    Json tracks = player_->track_list();
    bool any = false;
    if (tracks.is_array())
        for (const auto& t : tracks.items())
            if (t.is_object() && t.get("type").is_string() && t.get("type").str() == "audio") any = true;
    if (!any) return;  // not known yet
    surround_done_ = true;
    auto tid = prefs::surround_pick(tracks, pref("alang"));
    if (tid) {
        log_line("surround track: audio " + std::to_string(*tid));
        player_->select_track("audio", static_cast<int>(*tid));
    }
}
Json all_prefs() const {
    Json o = Json::object();
    for (const auto& s : prefs::SETTINGS)
        if (s.kind == "choice" || s.kind == "toggle") o.set(s.id, pref(s.id));
    return o;
}

void play(const Json& ch, const std::vector<Json>& rows, int idx, const std::string& cat) {
    const auto c = catalog();
    if (!c) return;
    if (cur_ && !py_eq(cur_->get("id"), ch.get("id"))) prev_ = cur_;
    cur_ = ch;
    zap_rows_ = rows;
    zap_idx_ = idx;
    zap_cat_ = cat;
    start_url(c->url(ch.get("id")), py_str(ch.get("name")), false);
    emit nowPlaying(cat == cat_ ? idx : -1);
}
void start_url(std::string url, const std::string& title, bool vod, double start_at = 0) {
    surround_done_ = false;
    rep_log_ = 0;
    early_ticks_ = 4;
    hw_retried_ = false;
    hw_retry_timer_.stop();
    start_ticks_ = 0;
    if (diagnostics()) start_trace_.start();
    url = udp_proxy_url(url, ss_get("armchair/pref_udpproxy", ""));
    if (!catchup_keep_) catchup_.reset();  // only a catch-up keeps its list
    remember_resume(true);                 // where the last film had got to
    back_pending_ = 0;
    jump_to_.reset();
    jump_timer_.stop();
    ref_.reset();
    delay_timer_.stop();
    stop_recording("Recording stopped: the channel changed");
    play_private_ = private_;
    cont_item_ = vod ? cont_pending_ : std::nullopt;
    cont_pending_.reset();
    vod_ = vod;
    title_ = title;
    last_url_ = url;
    last_title_ = title;
    last_vod_ = vod;
    trailer_on_ = trailer_next_;
    trailer_next_ = false;  // a trailer is not kept as watched
    if (trailer_on_) {
        player_->ytdl_raw = trailer_raw_;
        player_->extra_audio = trailer_audio_;
        player_->extra_headers = trailer_headers_;
    } else {
        player_->ytdl_raw.clear();
        player_->extra_audio.clear();
        player_->extra_headers.clear();
        trailer_retry_.reset();
    }
    trailer_raw_.clear();
    trailer_audio_.clear();
    trailer_headers_.clear();
    afr_pending_ = 0;
    player_->start_at = start_at;
    pos_ = vod ? std::max(0.0, start_at) : 0;
    last_pos_ = pos_;
    dur_ = 0;
    paused_ = false;
    pos_at_ = mono();
    stalls_ = 0;  // a film that carries on starts its bar where it carries on
    playing_ = true;
    got_frame_ = false;
    reported_ = false;
    emit frameChanged();
    now_ = "Playing " + title;
    set_status(now_ + " ...");
    if (!vod) {
        history_timer_.setInterval(static_cast<int>(prefs::to_int(pref("histdelay"))) * 1000);
        history_timer_.start();
    }  // restarts: only a stay is recorded
    stall_timer_.start();
    player_->catchup = catchup_.has_value();
    try {
        player_->play(url, title);
    } catch (...) {
        playing_ = false;
        history_timer_.stop();
        stall_timer_.stop();
        emit playerChanged();
        throw;
    }
    emit playbackStarted();
    emit playerChanged();
}
void zap_by(int delta) {
    if (vod_) return;  // up / down mean nothing in a film
    int n = static_cast<int>(zap_rows_.size());
    if (n < 2) return;
    int base = zap_idx_ >= 0 ? zap_idx_ : (delta > 0 ? -1 : 0);
    int i = (((base + delta) % n) + n) % n;
    play(zap_rows_[i], zap_rows_, i, zap_cat_);
}
void on_digit(const std::string& d) {
    player_->osd("Channel: " + number_.press(d), 2000);
    digit_timer_.start();
    emit playerChanged();
}
void commit_digits() {
    auto n = number_.take();
    emit playerChanged();
    if (!n) return;
    int i = find_by_number(zap_rows_, *n);
    if (i < 0) {
        player_->osd("No channel " + std::to_string(*n) + " in this list", 2500);
        return;
    }
    play(zap_rows_[i], zap_rows_, i, zap_cat_);
}
void on_enter() {
    if (!number_.text.empty()) {
        digit_timer_.stop();
        commit_digits();
    } else
        show_info();
}
std::string info_text(const Json& ch) {
    const Json* info = model.rows().epg(ch.get("id"));
    std::string star = favs_.count(ch.get("id").dump()) ? "  \xE2\x98\x85" : "";
    std::string head = py_str(or_(ch.get("num"), Json("")));
    if (head == "0") head.clear();
    std::string out = (head.empty() ? "" : head + "  ") + py_str(ch.get("name")) + star;
    if (info) {
        if (info->get("now").truthy())
            out += "\nNow: " + py_str(info->get("now")) +
                   (info->get("until").truthy() ? "   (until " + py_str(info->get("until")) + ")" : "");
        if (info->get("next").truthy()) out += "\nNext: " + py_str(info->get("next"));
    }
    return out;
}
void show_info() {
    if (!cur_ || !fetcher_ || vod_) return;
    const Json* info = model.rows().epg(cur_->get("id"));
    double now = std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
    if (!info || info->get("until_ts").number() < now) {
        osd_pending_ = true;
        fetcher_->request(cur_->get("id").dump());
    }  // shown again once it arrives
    player_->osd(info_text(*cur_));
}
void maybe_ended() {
    if (playing_ && player_idle_ &&
        !player_->idle_now()) {  // an old "idle" report: mpv is in fact playing (a channel started right at launch looked ended)
        log_line("idle report was old: mpv is playing, so playback is kept");
        player_idle_ = false;
        return;
    }
    if (player_idle_ && playing_ && catchup_continue()) return;
    if (player_idle_ && playing_) {
        playing_ = false;
        history_timer_.stop();
        stall_timer_.stop();
        if (!got_frame_ && !reported_ && !title_.empty()) set_status("Stopped before a picture appeared: " + title_);
        emit playerChanged();
        emit playbackEnded();
    }
}
void on_failed(const std::string& message) {  // mpv gave up before any picture, and said why
    if (trailer_failed(message)) return;
    if (catchup_next(message)) return;
    reported_ = true;
    stall_timer_.stop();
    if (catchup_) {
        log_line("catch-up failed on every address: " + message);
        set_status("Catch-up isn't available for " + (title_.empty() ? std::string("the channel") : title_) +
                       ": the provider would not play it",
                   true);
        return;
    }
    set_status("Couldn't play " + (title_.empty() ? std::string("the channel") : title_) + ": " + message + hint(), true);
}
std::string hint() const {
    const std::string note = catalog() ? catalog()->stream_note : "";
    return note.empty() ? "" : "  (your provider lists its stream server as " + note + "; this app uses the address you gave)";
}
void stalled() {
    if (playing_ && !got_frame_ && pos_ > 0) {
        got_frame_ = true;
        emit frameChanged();
        return;
    }  // it is playing: time is moving
    if (playing_ && !got_frame_ && catchup_next("no picture")) return;
    if (playing_ && !got_frame_)
        set_status("No picture from " + (title_.empty() ? std::string("the channel") : title_) + " after " +
                       std::to_string(STALL_SECS) +
                       "s - the provider may be slow, at its connection limit, or blocking the stream." + hint(),
                   true);
}
void watch_buffering() {
    double now = mono();
    bool dry = now - player_->underrun_at.load() < 1.5;  // the sound ran out
    bool waiting = playing_ && !paused_ && (now - pos_at_ > BUFFER_AFTER || dry);
    if (waiting == buffering_) return;
    buffering_ = waiting;
    if (waiting) {
        stall_t0_ = dry ? now : pos_at_;
        stalls_++;
        const auto ahead = player_->number("demuxer-cache-duration");
        char b[32];
        std::snprintf(b, sizeof b, "%.1f s", ahead.value_or(0.0));
        log_line(std::string("stall: ") + (dry ? "the sound ran dry" : "the picture stopped moving") + " (stall " +
                 std::to_string(stalls_) + " on this channel; data waiting in the buffer: " + (ahead ? b : "unknown") +
                 "; " + (vod_ ? "film" : "live") + ")");
    } else if (playing_) {
        char b[32];
        std::snprintf(b, sizeof b, "%.1f", now - stall_t0_);
        log_line(std::string("stall: over after ") + b + " s");
    }
    emit playerChanged();
}
void refresh_badges() {
    badges_.clear();
    for (const auto& t : make_badges(video_, Json(fps_ != 0 ? fps_ : fps_est_), audio_, hw_)) badges_.push_back(qs(t));
}
void on_prop(const std::string& name, const Json& value) {
    if (vod_ && rep_log_ < 14 &&
        (name == "time-pos" || name == "duration")) {  // the first reports of a film or recording, for tracing a bar that jumps
        char b[160];
        std::snprintf(b, sizeof b, "play report: %s = %.3f (shown: place %.3f of %.3f)", name.c_str(),
                      value.truthy() ? value.number() : 0.0, position(), duration());
        log_line(b);
        rep_log_++;
    }
    if (name == "pause") {
        paused_ = value.truthy();
        log_line(std::string("pause: ") + (paused_ ? "on" : "off") + (vod_ ? "" : " (live)"));
        pos_at_ = mono();
        if (paused_ && !vod_)
            delay_timer_.start();
        else
            delay_timer_.stop();
    }  // the delay grows while it waits                    // a pause is not a stall
    else if (name == "time-pos") {
        int old = static_cast<int>(pos_);
        double nv = value.truthy() ? value.number() : 0.0;
        if (nv != pos_) pos_at_ = mono();
        pos_ = nv;
        if (nv > 0) last_pos_ = nv;
        if (hold_) {
            auto h = held_();
            if (h && std::fabs(nv + catchup_base() - *h) < 3.0) hold_.reset();
        }  // mpv is there
        remember_resume();
        if (vod_ && playing_ &&
            steady_logged_ < 12) {  // why the bar would not carry on smoothly (a bar that steps back at each report)
            std::string why;
            if (!got_frame_) why += " no-first-frame";
            if (paused_) why += " paused";
            if (jump_to_) why += " jump-pending";
            if (held_()) why += " held-at-skip-target";
            if (back_pending_ > 0) why += " rewind-pending";
            if (why != steady_why_) {
                steady_why_ = why;
                steady_logged_++;
                log_line("bar: smooth play is " + (why.empty() ? std::string("on") : "off because" + why) + " (place " +
                         std::to_string(pos_) + ")");
            }
        }
        if (!ref_ && pos_ > 0 && !paused_) ref_ = std::make_pair(mono(), pos_);
        if (static_cast<int>(pos_) == old) {  // once a second is plenty
            if (vod_ && early_ticks_ > 0) {
                early_ticks_--;
                emit tickChanged();
            }  // but the first few count: a recording does not start at 0 (0.445 s in the log), and the bar must start from where
               // it really is
            return;
        }
        if (fps_ == 0 && fps_est_ == 0 && !paused_ && video_.truthy() && mono() >= screen_until_) {
            // the stream states no frame rate (mpv leaves it empty for many transport streams): measure it. Once settled it stays
            double m = measure_fps();
            double est = m > 0 ? snap_fps(m) : 0.0;
            static const double STD[] = {23.976, 24.0, 25.0, 29.97, 30.0, 50.0, 59.94, 60.0};
            bool std_rate = false;
            for (double r : STD)
                if (est == r) std_rate = true;
            if (std_rate) {
                fps_est_ = est;
                refresh_badges();
                match_rate(est);
            }  // match the screen to the measured rate
        }
    } else if (name == "duration")
        dur_ = value.truthy() ? value.number() : 0.0;
    else if (name == "track-list") {
        pick_surround();
        emit tracksChanged();
        return;
    } else if (name == "hwdec-current") {
        hw_ = value.truthy() ? py_str(value) : "";
        log_line("decoder: " + (hw_.empty() ? std::string("none yet") : hw_) +
                 ((hw_ != "" && hw_ != "no") ? " (hardware)" : " (software)"));
        // A stream that began part way through a picture lacks its set-up data, and mpv then sets up the software decoder and
        // keeps it. Once, a moment after, mpv is asked to choose again (the data has arrived by then); a computer with no
        // hardware decoding just says "no" again.
        if (hw_ == "no" && !hw_retried_ && player_->hwdec() != "no") {
            hw_retried_ = true;
            hw_retry_timer_.start();
        }
    } else if (name == "video-params") {
        video_ = value;
        fps_est_ = 0;
        fps_samples_.clear();
    }  // a new picture: measure again
    else if (name == "audio-params")
        audio_ = value;
    else if (name == "container-fps") {
        fps_ = value.truthy() ? value.number() : 0.0;
        match_rate(fps_);
    }
    if (name == "video-params" || name == "audio-params" || name == "container-fps" || name == "hwdec-current") refresh_badges();
    if (name == "time-pos" || name == "duration")
        emit tickChanged();
    else
        emit playerChanged();
}
