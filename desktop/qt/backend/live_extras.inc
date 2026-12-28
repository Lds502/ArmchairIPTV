// Live-TV extras: catch-up, rewinding, recording (internals)
// Part of class Backend (qt/backend.h): this file is included inside the class body, so it holds members, not a class of its own.

// ---- the live-TV extras: internals ----
struct Catchup {
    std::vector<std::string> urls;
    int i = 0;
    std::string name;
    Json ch;
    double at = 0, t0 = 0, end = 0, origin = 0, span_end = 0;
    bool free = false;
};
std::optional<Catchup> catchup_;
bool catchup_keep_ = false;
std::optional<double> jump_to_;
mutable std::optional<std::pair<double, double>> hold_;  // (place in the programme, since when): shown until mpv gets there
double back_pending_ = 0;                                // a rewind of a live channel waiting to be made
std::string steady_why_ = "?";
int steady_logged_ = 0;  // the bar log lines (above): the last reason, and how many were written
Json scrub_prog_;
std::optional<std::pair<double, double>> ref_;  // (monotonic time, picture time) when live began
QTimer jump_timer_, delay_timer_;
std::string rec_;

static std::string record_name(const std::string& title) {  // a safe file name for a recording of title
    std::string text = clean_text(Json(title)), base;
    bool dash = false;
    for (char c : text) {
        bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        if (ok) {
            base += c;
            dash = false;
        } else if (!dash) {
            base += '-';
            dash = true;
        }
    }
    size_t a = base.find_first_not_of('-'), b = base.find_last_not_of('-');
    base = a == std::string::npos ? "" : base.substr(a, b - a + 1);
    if (base.size() > 60) base = base.substr(0, 60);
    while (!base.empty() && base.back() == '-') base.pop_back();  // [:60] was cut after the strip, as Python does
    std::time_t t = std::time(nullptr);
    std::tm tm{};
    localtime_r(&t, &tm);
    char b2[32];
    std::strftime(b2, sizeof b2, "%Y%m%d-%H%M%S", &tm);
    return (base.empty() ? std::string("recording") : base) + "-" + b2 + ".ts";
}
std::string rec_dir() const {  // Settings > Playback > Recording folder (ARMCHAIR_REC overrides)
    if (const char* e = std::getenv("ARMCHAIR_REC"))
        if (*e) return e;
    std::string v = ss_get("armchair/pref_recdir", "");
    if (!v.empty()) return v;
    return home_dir() + "/Videos/Recordings";
}
void stop_recording(const std::string& why = "") {
    if (rec_.empty()) return;
    std::string path = rec_;
    rec_.clear();
    player_->record("");
    emit playerChanged();
    emit toast(qs(why.empty() ? "Recording saved: " + plat::native_path(path) : why));
}
double catchup_base() const {
    return catchup_ && vod_ ? catchup_->t0 - catchup_->origin : 0.0;
}
// where the bar stays until mpv reports the place a skip was made to
std::optional<double> held_() const {
    if (!hold_ || !vod_) return std::nullopt;
    if (mono() - hold_->second > 10.0) {
        hold_.reset();
        return std::nullopt;
    }
    return hold_->first;
}
double behind_raw() const {
    if (vod_ || !ref_) return 0.0;
    return std::max(0.0, (mono() - ref_->first) - (pos_ - ref_->second));
}
std::set<std::string> week_asked_;
void ask_week(const Json& sid) {  // by the whole channel: the fetcher's threads cannot read the model
    const Json* ch = model.rows().channel(sid);
    if (week_fetcher_ && ch) week_fetcher_->request(ch->dump());
}
Json prog_at(const Json& sid, double t) {  // the programme that was on channel sid at time t
    Json best;
    for (const auto& p : model.rows().all_progs(sid))
        if (p.get("start").number() <= t && t < p.get("stop").number() &&
            (best.is_null() || p.get("start").number() < best.get("start").number()))
            best = p;
    if (best.is_null() && week_fetcher_ && week_asked_.insert(sid.dump()).second) ask_week(sid);  // winding back past what is known: ask for the week
    return best;
}
void archive_play_start(const std::string& url, const std::string& label) {
    catchup_keep_ = true;
    try {
        start_url(url, label, true, catchup_->at);
    } catch (...) {
        catchup_keep_ = false;
        throw;
    }
    catchup_keep_ = false;
}
bool archive_play(const Json& ch, double start, double stop, const std::string& name, const std::string& title, double at = 0,
                  std::string label = "", std::optional<double> origin = std::nullopt,
                  std::optional<double> span_end = std::nullopt, bool free = false) {
    const auto cat = catalog();
    // Ask the provider for everything from the start up to now (and a margin), not just this programme: the stream then runs on through the
    // next programmes without a break, and the guide moves with the picture. (Asking for one programme's length gave a file that stuttered
    // and ended at the programme's end.) Never less than 30 minutes, never more than a day.
    const double want_min = std::min(1440.0, std::max(30.0, (wall_now() - start) / 60 + 15));
    const double url_stop = std::max(stop, start + (want_min - 2) * 60);
    auto urls = cat->catchup_urls(ch, start, url_stop);
    if (urls.empty()) {
        emit toast("Catch-up is not available here");
        return false;
    }
    std::time_t t = static_cast<std::time_t>(start);
    std::tm tm{};
    localtime_r(&t, &tm);
    char b[32];
    std::strftime(b, sizeof b, "%a %H:%M", &tm);
    std::string when = b;
    if (label.empty()) label = !title.empty() ? name + ": " + title : name + " (" + when + ")";
    Catchup c;
    c.urls = urls;
    c.name = label;
    c.ch = ch;
    c.at = at;
    c.t0 = start;
    c.end = stop;
    c.origin = origin ? *origin : start;
    c.span_end = span_end ? *span_end : stop;
    c.free = free;
    log_line("catch-up: " + name + " " + when + " (" + std::to_string(urls.size()) + " addresses to try)");
    zap_rows_.clear();
    zap_idx_ = -1;
    cur_ = ch;
    catchup_ = c;
    archive_play_start(urls[0], label);
    return true;
}
bool catchup_next(const std::string& why) {  // the address just tried gave no picture: try the next one
    if (!catchup_ || catchup_->i + 1 >= static_cast<int>(catchup_->urls.size())) return false;
    log_line("catch-up: address " + std::to_string(catchup_->i + 1) + " gave nothing (" + why + "); trying " +
             std::to_string(catchup_->i + 2) + " of " + std::to_string(catchup_->urls.size()));
    catchup_->i++;
    archive_play_start(catchup_->urls[catchup_->i], catchup_->name);
    return true;
}
// a catch-up stream ran out: carry on from where it stopped (the next programme), or go live once that is the present
bool catchup_continue() {
    if (!(catchup_ && vod_) || !got_frame_) return false;
    // mpv drops time-pos when the file ends (pos_ is then 0, which would play this programme again): go on from the last place it reported
    double at = std::max(pos_, last_pos_);
    if (dur_ > 0 && at > dur_ - 10) at = std::max(at, dur_);
    double wall = catchup_->t0 + at;
    if (wall > wall_now() - 90) {
        log_line("catch-up reached the present: going live");
        goLive();
        return true;
    }
    log_line("catch-up ended: carrying on");
    Catchup c = *catchup_;
    archive_play(c.ch, wall, std::max(c.end, wall + 1800), "", "", 0.0, c.name, c.origin, c.span_end, c.free);
    return true;
}
// a jump in a catch-up programme to `target` seconds into the file; what is already received is skipped through as usual
bool catchup_jump(double target) {
    if (!(catchup_ && vod_)) return false;
    auto [lo, hi] = player_->cache_range();
    if (lo <= target && target <= hi - 2 && !jump_to_) return false;
    jump_to_ = target;  // beyond it: ask the provider, once the presses stop
    jump_timer_.setInterval(400);
    jump_timer_.start();
    emit playerChanged();
    return true;
}
void flush_jump() {  // the presses have stopped: go where the bar was taken
    scrub_prog_ = Json();
    {
        char b[160];
        std::snprintf(b, sizeof b, "scrub: presses stopped (%s, wound back %.0f s, jump %s)", vod_ ? "catch-up or film" : "live",
                      back_pending_, jump_to_ ? "yes" : "no");
        log_line(b);
    }
    if (!vod_ && back_pending_ > 0) {
        double back = back_pending_;
        back_pending_ = 0;
        if (!cur_ || !catalog()) {
            emit playerChanged();
            return;
        }
        double now = wall_now();
        Json ch = *cur_;
        double start = std::max(now - behind_raw() - std::max(back, 60.0), now - Catalog::archive_days(ch) * 86400.0 + 900);
        archive_play(ch, start, now + 2 * 3600, py_str(ch.get("name")), "", 0.0, "", std::nullopt, now + 2 * 3600, true);
        return;
    }
    if (!jump_to_ || !vod_) {
        jump_to_.reset();
        return;
    }
    double target = *jump_to_;
    if (!catchup_) {  // a film: one seek, now
        pos_ = std::max(0.0, target);
        pos_at_ = mono();
        hold_ = std::make_pair(pos_, mono());
        jump_to_.reset();
        player_->seek_to(pos_);
        emit playerChanged();
        return;
    }
    auto [lo, hi] = player_->cache_range();
    if (lo <= target && target <= hi - 2) {  // already received: skip through it
        pos_ = std::max(0.0, target);
        pos_at_ = mono();
        hold_ = std::make_pair(pos_ + catchup_base(), mono());
        jump_to_.reset();
        player_->seek_to(pos_);
        emit playerChanged();
        return;
    }
    Catchup c = *catchup_;
    double wall = std::max(c.t0 + target, wall_now() - Catalog::archive_days(c.ch) * 86400.0 + 600);
    if (wall > wall_now() - 30) {
        jump_to_.reset();
        goLive();
        return;
    }  // the end of the bar is live: go there
    log_line("catch-up: jumping");
    hold_ = std::make_pair(wall - c.origin, mono());
    archive_play(c.ch, wall, std::max(c.end, wall + 1800), "", "", 0.0, c.name, c.origin, c.span_end, c.free);
}
void seek_by(double secs) {
    if (vod_) {
        // films and catch-up: the bar moves with every press and the stream follows once, when the presses stop
        double base;
        auto held = held_();
        if (jump_to_)
            base = *jump_to_;
        else if (held)
            base = *held - catchup_base();
        else
            base = pos_;
        double target = base + secs;
        if (!catchup_)
            target = std::max(0.0, dur_ > 0 ? std::min(target, dur_) : target);
        else {
            if (catchup_->free) {  // wound back from live: the whole archive, oldest the provider keeps to now
                double oldest = wall_now() - Catalog::archive_days(catchup_->ch) * 86400.0 + 900;
                target = std::max(std::min(target, wall_now() - 30 - catchup_->t0), oldest - catchup_->t0);
            } else {
                // The bar may go anywhere from where this catch-up began (the programme it was opened on) to the present, across the
                // programmes in between: the stream is one long run now, not one programme.
                target = std::min(target, wall_now() - 30 - catchup_->t0);
                target = std::max(target, catchup_->origin - catchup_->t0);
            }
        }
        {
            char b[200];
            std::snprintf(b, sizeof b, "scrub: press %+.0f s, bar from %.1f to %.1f (%s; mpv at %.1f, held %s, jump pending %s)",
                          secs, base, target, catchup_ ? "catch-up" : "film", pos_, held ? "yes" : "no", jump_to_ ? "yes" : "no");
            log_line(b);
        }
        jump_to_ = target;
        jump_timer_.setInterval(secs < 0 ? 2000 : 400);
        jump_timer_.start();  // back almost always reopens the stream: wait longer
        if (catchup_)
            emit playerChanged();
        else
            emit scrubMoved();
        return;
    }
    if (cur_ && catalog() && Catalog::archive_days(*cur_) &&
        (back_pending_ > 0 || (secs < 0 && player_->cache_behind() < -secs + 1))) {
        // further back than the picture already received: the provider's archive has it; opened once, where the presses stop
        double room = Catalog::archive_days(*cur_) * 86400.0 - 900 - behind_raw();
        back_pending_ = std::max(0.0, std::min(back_pending_ - secs, room));
        {
            char b[160];
            std::snprintf(b, sizeof b, "scrub: live press %+.0f s, wound back %.0f s so far (the stream itself is %.1f s behind)",
                          secs, back_pending_, behind_raw());
            log_line(b);
        }
        if (back_pending_ > 0) {
            jump_timer_.setInterval(2000);
            jump_timer_.start();
        } else
            jump_timer_.stop();
        emit playerChanged();
        return;
    }
    player_->seek(secs);
}
