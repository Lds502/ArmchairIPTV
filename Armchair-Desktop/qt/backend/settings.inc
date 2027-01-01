// Settings (internals)
// Part of class Backend (qt/backend.h): this file is included inside the class body, so it holds members, not a class of its own.

// ---- settings internals ----
inline static const std::vector<std::string> LAYOUTS{"classic", "cinema", "list", "guide", "custom"},
    PREVIEW_SIZES{"auto", "small", "medium", "large", "huge"}, PREVIEW_SIDES{"left", "right"},
    GROUP_BY{"country", "content", "off"}, MENU_SIZES{"xsmall", "small", "normal", "large"},
    EPG_SHIFTS{"auto", "-120", "-90", "-60", "-30", "0", "30", "60", "90", "120"},
    DECODERS{"auto", "vaapi", "vaapi-copy", "nvdec", "nvdec-copy", "no"};
int settings_rev_ = 0;
bool guide_hold_ = false, layout_checked_ = false;
std::string clear_range_ = "86400", last_url_, last_title_;
bool last_vod_ = false;
std::map<std::string, std::string> guide_note_;

std::string choice(const std::string& key, const std::vector<std::string>& allowed, const std::string& dflt) const {
    std::string v = ss_get(key, dflt);
    return in(allowed, v) ? v : dflt;
}
void set_choice(const std::string& key, const std::vector<std::string>& allowed, const std::string& name) {
    if (!in(allowed, name)) return;
    store_.set(key, name);
    store_.sync();
    emit layoutChanged();
}
void bump() {
    settings_rev_++;
    pref_cache_.clear();
    emit settingsChanged();
}
void set_guide_hold(bool on) {
    if (guide_hold_ != on) {
        guide_hold_ = on;
        emit guideHoldChanged();
    }
}
static bool st_is_action(const std::string& sid) {
    const prefs::Setting* s = prefs::by_id(sid);
    return s && s->kind == "action";
}
static prefs::Pairs own_choices_of(const prefs::Setting& st) {
    if (const prefs::Pairs* oc = prefs::own_choices(st.id)) return *oc;
    return st.choices;
}
std::string auto_key() const {
    return "armchair/epgauto_" + (catalog() && !catalog()->pid.empty() ? catalog()->pid : std::string("x"));
}
std::string pinned_names() const {
    std::string o;
    for (const auto& p : pin_names()) o += (o.empty() ? "" : ", ") + p;
    return o;
}
std::vector<std::string> saved_searches() const {
    std::vector<std::string> v;
    std::string s = ss_get("armchair/searches", "");
    size_t a = 0;
    while (a <= s.size()) {
        size_t b = s.find('\x1f', a);
        if (b == std::string::npos) b = s.size();
        if (b > a) v.push_back(s.substr(a, b - a));
        a = b + 1;
    }
    return v;
}
bool keeps_searches() const {
    return pref("savesearch") == "on" && !private_;
}

// Some rows only mean something with another one set a certain way.
bool row_shown(const std::string& sid) {
    if (sid == "menusize" || sid == "previewsize" || sid == "previewside")
        return layoutCustom();              // only the Custom style lets them be chosen
    if (sid == "grouporder") return false;  // one Sort setting orders channels and groups now
    if (sid == "pinned" || sid == "groupview") return ss(groupBy()) != "off";
    if (sid == "tmdbkey" || sid == "tmdbtest" || sid == "tmdbmode" || sid == "tmdbeps" || sid == "tmdbinfo" || sid == "tmdblang")
        return pref("tmdb") == "on";
    if (sid == "imdbupdate") return pref("imdb") == "on";
    if (sid == "postersize") return pref("vodview") != "list";
    if (sid == "listrows" || sid == "listtext" || sid == "listwidth") return pref("vodview") == "list";
    return true;
}
std::string pref_text(const prefs::Setting& st, const std::string& value) {
    if (st.id == "theme" && value == "custom") return "Custom";
    if (st.id == "clearhist") {
        auto it = guide_note_.find("clearhist");
        return it != guide_note_.end() ? it->second : "Clear " + prefs::label_of(own_choices_of(st), clear_range_);
    }
    if (st.id == "recdir") return shown_path(rec_dir());
    if (st.id == "wipeall" || st.id == "resetall") {
        auto it = guide_note_.find(st.id);
        return it != guide_note_.end() ? it->second : "";
    }
    if (st.id == "recfree") return rec_free_text();
    if (st.id == "refreshguide" || st.id == "clearepg" || st.id == "checkepg") {
        auto it = guide_note_.find(st.id);
        return it != guide_note_.end() ? it->second : "";
    }
    if (st.id == "contents") {
        auto t = prefs::parse_totals(ss_get("armchair/totals_" + (catalog() ? catalog()->pid : std::string()), ""));
        auto d = prefs::describe_totals(static_cast<long long>(t.get("live").number()),
                                        static_cast<long long>(t.get("movies").number()),
                                        static_cast<long long>(t.get("shows").number()));
        return d.empty() ? "Counted once the playlist has loaded" : d;
    }
    if (st.id == "account") return account_.empty() ? "Not checked yet" : account_;
    if (st.id == "library") return library_.empty() ? "Not checked yet" : library_;
    if (st.id == "imdbupdate") return imdb_status();
    if (st.id == "updatecheck") return update_status();
    if (st.id == "tmdbtest")
        return !tmdb_note_.empty() ? tmdb_note_ : (tmdb_key().empty() ? "Enter a key first" : "Not checked yet");
    if (st.id == "tmdbkey")
        return value.size() > 8
                   ? std::string(
                         "\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2") +
                         value.substr(value.size() - 4)
                   : (value.empty() ? "None" : "Set");
    if (st.kind == "text") return value.empty() ? "None" : value;
    if (st.kind == "action" && st.choices.empty()) return "";
    return prefs::label_of(own_choices_of(st), value);
}
void migrate_layout() {
    if (layout_checked_) return;
    layout_checked_ = true;
    if (!ss_get("armchair/layout_v2", "").empty()) return;
    store_.set("armchair/layout_v2", "1");
    bool used = false;
    for (const auto& k : store_.keys())
        if (k.rfind("armchair/", 0) == 0 && k != "armchair/layout_v2") used = true;
    if (used && ss_get("armchair/groupby", "").empty())
        store_.set("armchair/groupby", "country");  // someone already using the app keeps the by-country groups
    if (ss_get("armchair/layout", "classic") == "classic") {
        const std::pair<const char*, const char*> preset[] = {
            {"menusize", "normal"}, {"previewsize", "auto"}, {"previewside", "left"}};
        for (const auto& p : preset)
            if (ss_get(std::string("armchair/") + p.first, p.second) != p.second) {
                store_.set("armchair/layout", "custom");
                break;
            }
    }
    store_.sync();
}
// what the stored choices do: mpv's options, the logo folder, the guide's storage, the live stream's format
void apply_prefs() {
    Json vals = all_prefs();
    items.imdb_on = pref("imdb") == "on";
    player_->set_options(prefs::mpv_options(vals));
    auto au = prefs::audio_settings(vals);
    player_->set_audio(au.first, au.second);
    logo_dir_->configure(ss_get("armchair/pref_logosdir", ""), pref("logosfuzzy") == "on", pref("logosprio") == "folder");
    if (source_ && source_->guide) {
        int days = static_cast<int>(prefs::to_int(pref("epgdays")));
        if (days <= 0) days = 7;
        bool desc = !ss_get("armchair/pref_epgdesc", "").empty() ? pref("epgdesc") != "off" : !lightMode();
        source_->guide->set_trim(days, desc, ss_get("armchair/pref_epgextra", ""));
    }
    if (catalog()) {
        catalog()->live_fmt = pref("livefmt");
        catalog()->show_recent = pref("recentrow") == "on";
    }
}
void apply_epg_shift() {
    const auto c = catalog();
    if (!c) return;
    std::string v = ss(epgShift());
    std::optional<double> own, found;
    if (v != "auto") own = std::atoi(v.c_str()) * 60.0;
    c->note = [](const std::string& t) { log_line(t); };
    c->on_shift = [this, gen = src_gen_.load()](double sh) {
        post([this, gen, sh] {
            if (gen == src_gen_) on_shift_found(sh);
        });
    };
    if (v == "auto") {
        std::string saved = ss_get(auto_key(), "");
        if (!saved.empty()) {
            found = std::atof(saved.c_str());
            log_line("guide: using the earlier XMLTV comparison");
        }
    }
    c->set_shift(own, found);
}
void on_shift_found(double shift) {
    if (!catalog() || ss(epgShift()) != "auto") return;
    store_.set(auto_key(), py_str(Json(shift)));
    store_.sync();
    if (shift != 0) model.clearEpg();
}
void refresh_playlist() {
    if (!source_ || !source_->saved) {
        emit toast("Nothing is kept on disk for this playlist");
        return;
    }
    emit toast("Renewing the playlist...");
    auto src = source_;
    work("reloaded", 0, [src](Payload&) { src->saved->refresh(true); });
}
void clear_pictures() {
    int n = 0;
    std::error_code ec;
    for (auto& f : std::filesystem::directory_iterator(app_dir() + "/art", ec))
        if (f.is_regular_file(ec) && std::filesystem::remove(f.path(), ec)) n++;
    emit toast("Cleared " + qs(std::to_string(n)) + " pictures. They load again as you browse");
    if (catalog() && section_ == "tv" && !cat_.empty()) loadChannels(qs(cat_));
}
// A choice was made on the Settings screen: store it and do what it means.
void store_pref(const std::string& sid, const std::string& value) {
    if (sid == "imdb" && value == "on" && (pref("tmdb") != "on" || tmdb_key().empty())) {
        emit toast("Switch on TMDB and enter its key first (Extra details). IMDb ratings need it for titles the IMDb list cannot place");
        return;
    }
    if (sid == "theme")
        setTheme(qs(value));
    else if (sid == "usecustom") {
        if (value == "on")
            use_custom_theme();
        else {
            std::string prev = ss_get("armchair/theme_prev", "rose");
            setTheme(qs(prev == "custom" || prev.empty() ? "rose" : prev));
        }
    } else if (sid == "accent") {
        store_.set("armchair/accent", value);
        store_.sync();
        emit accentChanged();
    } else if (sid == "layout")
        setLayout(qs(value));
    else if (sid == "menusize")
        setMenuSize(qs(value));
    else if (sid == "previewsize")
        setPreviewSize(qs(value));
    else if (sid == "previewside")
        setPreviewSide(qs(value));
    else if (sid == "groupby")
        setGroupBy(qs(value));
    else if (sid == "grouporder")
        setGroupOrder(qs(value));
    else if (sid == "decoder")
        setDecoder(qs(value));
    else if (sid == "epgshift")
        setEpgShift(qs(value));
    else if (sid == "useragent") {
        store_.set("armchair/pref_useragent", value);
        pref_cache_.clear();
        store_.sync();
        emit toast("Applies when the playlist loads again");
    } else if (sid == "private")
        set_private(value == "on");
    else if (sid == "afr" && value == "on" && afr_ && !afr_->available())
        emit toast(qs("Can't match the refresh rate: " + afr_->reason));
    else if (sid == "autostart")
        set_autostart(value == "on");
    else {
        store_.set("armchair/pref_" + sid, value);
        pref_cache_.clear();
        store_.sync();
        apply_prefs();
        if (in(prefs::CUSTOM_ROWS, sid)) use_custom_theme();  // changing a colour shows it
        if (sid.compare(0, 4, "tmdb") == 0 && sid != "tmdbtest") tmdb_changed();
        if (sid == "imdb") {
            imdb_reset();
            if (value == "on") {
                imdb_tried_ = false;
                imdb_maybe_update();
            }
            tmdb_changed();  // the pages shown are made again with or without IMDb's rating
        }
        if (sid == "vodprefixes") items.refreshNames();
        if (sid == "recommend" || sid == "privfav" || sid == "privcont") refresh_rec_cats();
        if (sid == "afr" && value == "off") screen_back();
        if (sid == "keepawake" && awake_) awake_->set(value == "on");
        if (sid == "vodgroups") {
            rows_have_ = false;
            emit rowsChanged();
        }
        if (sid == "savesearch") {
            if (value == "off") clearSearches();
            emit searchChanged();
        }
        if (sid == "sortby") {
            rows_have_ = false;
            emit groupByChanged();
            emit rowsChanged();
        }
        if (sid == "lightmode") {
            apply_prefs();
            sec_cats_.erase("movies");
            sec_cats_.erase("shows");
            emit settingsChanged();
        }
        if ((sid == "cleannames" || sid == "sortby" || sid == "favfirst" || sid == "logosprio" || sid == "logosdir" ||
             sid == "logosfuzzy") &&
            catalog() && section_ == "tv" && !cat_.empty())
            loadChannels(qs(cat_));
        if (sid == "recentrow" || sid == "favrow") emit categoriesChanged();
        if (sid == "groupview") {
            open_.erase("tv");
            emit categoriesChanged();
        }  // nothing starts opened
        if (sid == "font") emit toast("The new font is used everywhere from the next start");
    }
    bump();
}
void use_custom_theme() {
    if (theme_s() != "custom") {
        store_.set("armchair/theme_prev", theme_s());
        setTheme("custom");
    }
}
void set_private(bool on) {
    bool was = private_;
    private_ = on;
    if (on && !was) {  // recommendations and remembered searches are off for the length of private viewing
        store_.set("armchair/recommend_prev", pref("recommend"));
        store_.set("armchair/pref_recommend", "off");
        store_.set("armchair/savesearch_prev", pref("savesearch"));
        store_.set("armchair/pref_savesearch", "off");
    } else if (was && !on) {
        std::string p = ss_get("armchair/recommend_prev", "");
        if (!p.empty()) {
            store_.set("armchair/pref_recommend", p);
            store_.remove("armchair/recommend_prev");
        }
        std::string q = ss_get("armchair/savesearch_prev", "");
        if (!q.empty()) {
            store_.set("armchair/pref_savesearch", q);
            store_.remove("armchair/savesearch_prev");
        }
    }
    pref_cache_.clear();
    refresh_rec_cats();  // recommendations hide while private
    emit toast(on ? "Private viewing is on until the app closes" : "Private viewing is off");
    emit searchChanged();
}
