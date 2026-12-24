// The properties the QML reads: settings-backed values, and the TV screens' own state
// Part of class Backend (qt/backend.h): this file is included inside the class body, so it holds members, not a class of its own.

// ---- properties ----
QVariantList categories() {
    return to_list(rows());
}
QString status() const {
    return qs(status_);
}
QString problem() const {
    return qs(problem_);
}
bool loading() const {
    return pending_ > 0;
}
QString section() const {
    return qs(section_);
}
QString groupBy() const {
    std::string v = ss_get("armchair/groupby", "off");
    return qs(v == "country" || v == "content" ? v : "off");
}
QString groupOrder() const {
    return qs(prefs::group_order_for(pref("sortby")));
}
bool groupScreen() const {
    return pref("groupview") == "screen";
}
bool favRow() const {
    return pref("favrow") != "off";
}
bool recentRow() const {
    return pref("recentrow") == "on";
}
QVariantList groupLogos() const {
    return logos_;
}
bool importing() const {
    return imp_on_.load() && !imp_skip_.load();
}
QString importText() const {
    return qs(imp_text_);
}
double importFraction() const {
    return imp_frac_;
}
bool lightMode() const {
    return prefs::is_light(pref("lightmode"), prefs::mem_total_mb(), static_cast<int>(std::thread::hardware_concurrency()));
}

// ---- settings-backed properties ----
QString theme() const {
    std::string v = ss_get("armchair/theme", "rose");
    return qs(v.empty() ? "rose" : v);
}
std::string theme_s() const {
    return ss(theme());
}
static bool in(const std::vector<std::string>& set, const std::string& v) {
    return std::find(set.begin(), set.end(), v) != set.end();
}
QString layout() {
    migrate_layout();
    std::string v = ss_get("armchair/layout", "classic");
    return qs(in(LAYOUTS, v) ? v : "classic");
}
bool layoutCustom() {
    return ss(layout()) == "custom";
}
QString previewSize() {
    return qs(ss(layout()) != "custom" ? "auto" : choice("armchair/previewsize", PREVIEW_SIZES, "auto"));
}
QString previewSide() {
    return qs(ss(layout()) != "custom" ? "left" : choice("armchair/previewside", PREVIEW_SIDES, "left"));
}
QString menuSize() {
    if (ss(layout()) != "custom") return "normal";
    std::string v = ss_get("armchair/menusize", "normal");
    if (v == "compact") return "small";  // what "small" was called before
    return qs(in(MENU_SIZES, v) ? v : "normal");
}
QString decoder() const {  // the three choices; older files hold "auto", "nvdec" or "nvdec-copy"
    std::string v = ss_get("armchair/decoder", "vaapi");
    if (v == "nvdec-copy" || v == "vaapi-copy") return "vaapi-copy";
    return qs(v == "no" ? "no" : "vaapi");
}
QString epgShift() const {
    std::string v = ss_get("armchair/epgshift", "auto");
    return qs(in(EPG_SHIFTS, v) ? v : "auto");
}
QString accent() const {
    std::string v = ss_get("armchair/accent", "theme");
    bool hex = v.size() == 7 && v[0] == '#' && v.find_first_not_of("0123456789abcdefABCDEF", 1) == std::string::npos;
    return qs(v == "theme" || hex ? v : "theme");
}
QString themeShade() const {
    return qs(pref("themeshade"));
}
QString appIconPick() const {
    return qs(pref("appicon"));
}
QString customBg() const {
    auto h = prefs::clean_hex(pref("cbg"));
    return qs(h.empty() ? "#121214" : h);
}
QString customText() const {
    auto h = prefs::clean_hex(pref("ctext"));
    return qs(h.empty() ? "#ececf0" : h);
}
QString customSurface() const {
    return qs(prefs::clean_hex(pref("csurface")));
}  // "" = worked out
QString customAccent() const {
    auto h = prefs::clean_hex(pref("caccent"));
    return qs(h.empty() ? "#4c8dff" : h);
}
int skipBar() const {
    return static_cast<int>(prefs::to_int(pref("skipbar")));
}
int skipButton() const {
    return static_cast<int>(prefs::to_int(pref("skipbtn")));
}
QString backExit() const {
    return qs(pref("backexit"));
}
QString backPlay() const {
    return qs(pref("backplay"));
}
double cornerScale() const {
    std::string c = pref("corners");
    return c == "sharp" ? 0.2 : c == "round" ? 1.7 : 1.0;
}
int uiTransparency() const {
    return static_cast<int>(std::max<long long>(0, std::min<long long>(60, prefs::to_int(pref("uitrans")))));
}
int searchDelay() const {
    return lightMode() ? 600 : 350;
}
bool motionOn() const {
    return pref("motion") == "on";
}
bool clock12() const {
    return pref("clock") == "12h";
}
QString fontFamily() const {
    return qs(pref("font"));
}
bool menuSoundsOn() const {
    return pref("navsound") == "on";
}
std::string menuSoundVolume() const {
    return pref("navvol");
}
bool videoFillsScreen() const {
    return ui_full_ && playing_;
}  // the arrow keys seek then: no sound
QString posterSize() const {
    return qs(pref("postersize"));
}
QString vodView() const {
    return qs(pref("vodview"));
}
QString vodInfo() const {
    return "medium";
}  // fixed: the details area is always Normal
QString listRows() const {
    return qs(pref("listrows"));
}
QString listText() const {
    return qs(pref("listtext"));
}
QString listWidth() const {
    return qs(pref("listwidth"));
}
int settingsRev() const {
    return settings_rev_;
}
double videoScale() const {
    return 1.0;
}
bool guideHold() const {
    return guide_hold_;
}
QVariantList settingSections() const {
    QVariantList l;
    for (const auto& p : prefs::SECTIONS) {
        QVariantMap m;
        m["id"] = qs(p.id);
        m["label"] = qs(p.label);
        m["help"] = qs(p.help);
        l << m;
    }
    return l;
}
QVariantList settingSubsections() const {
    QVariantList l;
    for (const auto& p : prefs::SUBSECTIONS) {
        QVariantMap m;
        m["id"] = qs(p.id);
        m["label"] = qs(p.label);
        m["help"] = qs(p.help);
        m["parent"] = qs(prefs::pair_get(prefs::PARENT, p.id));
        l << m;
    }
    return l;
}

// ---- the TV screens' own properties ----
QVariantList playlists() {
    QVariantList l;
    try {
        for (const auto& r : playlist_rows(store_)) l << to_variant(r);
    } catch (...) {
    }
    return l;
}
QVariantList sourceKinds() const {
    QVariantList l;
    const std::pair<const char*, const char*> k[] = {{"xtream", "Xtream Codes (server + login)"},
                                                     {"m3u", "M3U playlist (URL)"},
                                                     {"stalker", "Stalker / Ministra portal (URL + MAC)"}};
    for (const auto& p : k) {
        QVariantMap m;
        m["key"] = p.first;
        m["label"] = p.second;
        l << m;
    }
    return l;
}
QVariantList refreshChoices() const {
    QVariantList l;
    for (const auto& p : REFRESH_CHOICES) {
        QVariantMap m;
        m["key"] = p.first;
        m["label"] = p.second;
        l << m;
    }
    return l;
}
// Now and next on the channel playing, for the controls.
QVariantMap overlay() const {
    QVariantMap out;
    if (vod_ || !cur_) return out;
    // The same list the guide draws (the provider's short guide and the week), not the short guide alone: a provider that
    // lists a double bill once leaves the programme on now missing from its short guide, and the controls then showed the
    // channel name and a bar at the start.
    const std::vector<Json> keep = model.rows().all_progs(cur_->get("id"));
    if (keep.empty()) return out;
    double now = std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
    const Json* cur = nullptr;
    const Json* nxt = nullptr;
    for (const auto& p : keep) {
        if (p.get("stop").number() <= now) continue;
        if (p.get("start").number() <= now) {
            if (!cur || p.get("start").number() < cur->get("start").number()) cur = &p;
        } else if (!nxt || p.get("start").number() < nxt->get("start").number())
            nxt = &p;
    }
    if (cur) {
        out["now"] = to_variant(cur->get("title"));
        out["nowStart"] = cur->get("start").number();
        out["nowStop"] = cur->get("stop").number();
    }
    if (nxt) {
        out["next"] = to_variant(nxt->get("title"));
        out["nextStart"] = nxt->get("start").number();
        out["nextStop"] = nxt->get("stop").number();
    }
    return out;
}
bool screenSwitching() const {
    return mono() < screen_until_;
}
bool vodPlaying() const {
    return playing_ && vod_;
}

bool embedded() const {
    return args_.embedded;
}
bool playing() const {
    return playing_;
}
double time_pos_now() {
    if (!player_) return -1;
    Json v = player_->freeze_props().get("time_pos");
    return v.is_number() ? v.number() : -1;
}
std::string freeze_line() {  // what mpv is doing while nothing is being drawn (window thread)
    if (!player_) return "";
    Json st = player_->freeze_props();
    auto n = [&](const char* k) {
        Json v = st.get(k);
        return v.is_null() ? std::string("?") : (v.is_string() ? py_str(v) : v.dump());
    };
    return "mpv: position " + n("time_pos") + " s, core idle " + n("core_idle") + ", paused " + n("pause") +
           ", waiting for data " + n("paused_for_cache") + ", seeking " + n("seeking") + ", at the end " + n("eof_reached") +
           ", buffer " + n("cache_buffering_state") + " %, data held " + n("demuxer_cache_duration") + " s, video " +
           n("video_codec") + ", decoder " + n("hwdec_current");
}
std::string start_line(int tick) {  // one line of the trace of the first seconds of a play (window thread)
    if (!player_) return "";
    Json st = player_->start_props();
    auto n = [&](const char* k) {
        Json v = st.get(k);
        return v.is_null() ? std::string("?") : (v.is_string() ? py_str(v) : v.dump());
    };
    char head[24];
    std::snprintf(head, sizeof head, "start +%.1f s: ", tick * 0.5);
    return std::string(head) + "position " + n("time_pos") + ", picture behind sound by " + n("avsync") + " s, dropped late " +
           n("frame_drop_count") + ", delayed " + n("vo_delayed_frame_count") + ", decoder dropped " +
           n("decoder_frame_drop_count") + ", " + n("estimated_vf_fps") + " fps, data held " + n("demuxer_cache_duration") +
           " s, waiting for data " + n("paused_for_cache") + ", idle " + n("core_idle");
}
std::string playback_line() {  // how playback is going, for the log (window thread)
    if (!player_) return "";
    Json st = player_->stats();
    auto n = [&](const char* k) {
        Json v = st.get(k);
        return v.is_number() ? v.dump() : std::string("?");
    };
    Json fps = st.get("estimated_vf_fps");
    char buf[32] = "?";
    if (fps.is_number()) std::snprintf(buf, sizeof buf, "%.1f", fps.number());
    return std::string("video ") + buf + " fps (stream says " + n("container_fps") + "), dropped " +
           n("decoder_frame_drop_count") + " by the decoder, " + n("frame_drop_count") + " late when drawing, " +
           n("vo_delayed_frame_count") + " delayed; mpv thinks the screen runs at " + n("display_fps") + " Hz (measured " +
           n("estimated_display_fps") + ")";
}
bool paused() const {
    return paused_;
}
bool buffering() const {
    return buffering_;
}
double position() const {
    double base = catchup_base();
    if (jump_to_ && vod_) return std::max(0.0, *jump_to_ + base);  // a skip being made: the bar goes there now
    auto held = held_();
    if (held) return *held;
    return pos_ + base;
}
double duration() const {
    if (catchup_ && vod_) {
        double end = std::min(catchup_->span_end, wall_now());
        return std::max(dur_ + catchup_base(), end - catchup_->origin);
    }
    return dur_;
}
QVariantList badges() const {
    return badges_;
}
QString typed() const {
    return qs(number_.text);
}
bool waitingFrame() const {
    return playing_ && !got_frame_;
}
int hudSeconds() const {
    return static_cast<int>(prefs::to_int(pref("hudsecs")));
}
QVariantMap current() const {
    QVariantMap m;
    if (vod_ || !cur_) {
        m.insert("name", qs(title_));
        m.insert("num", 0);
        m.insert("icon", "");
        m.insert("vod", true);
        m.insert("id", "");
        m.insert("fav", false);
        m.insert("catchup", catchup_.has_value() && cur_.has_value());
        return m;
    }
    m.insert("name", qs(py_str(cur_->get("name"))));
    m.insert("num", to_variant(or_(cur_->get("num"), Json(0))));
    m.insert("icon", qs(py_str(or_(cur_->get("icon"), Json("")))));
    m.insert("vod", false);
    m.insert("id", to_variant(cur_->get("id")));
    m.insert("fav", favs_.count(cur_->get("id").dump()) > 0);
    m.insert("catchup", false);
    return m;
}

int initialCategory() {
    return initial_category_();
}
int initial_category_() {
    // The list opens on "All channels" (wherever the sort order put it).
    auto at = [](const std::vector<Json>& v) {
        for (size_t i = 0; i < v.size(); i++)
            if (py_str(v[i].get("id")) == ALL_ID) return static_cast<int>(i);
        return 0;
    };
    if (section_ != "tv" || !catalog() || cats_.empty()) return initial_;
    if (ss(groupBy()) == "off") return at(shown(cats_));
    return at(rows());
}
