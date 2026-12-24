// Small accessors: the player, close, forgetting cached settings
// Part of class Backend (qt/backend.h): this file is included inside the class body, so it holds members, not a class of its own.

// ---- settings ----
Player* player() {
    return player_.get();
}
void close() {
    if (closed_) return;
    closed_ = true;
    if (afr_ && afr_->undo) afr_->restore();
    try {
        stop_recording();
    } catch (...) {
    }
    try {
        remember_resume(true);
    } catch (...) {
    }
    if (art_) art_->close();
    history_timer_.stop();
    stall_timer_.stop();
    buffer_timer_.stop();
    if (player_) player_->stop();
}
std::string pref(const std::string& sid) const {
    if (sid == "theme") return ss(theme());
    if (sid == "usecustom") return ss(theme()) == "custom" ? "on" : "off";
    if (sid == "accent") return ss(accent());
    if (sid == "decoder") return ss(decoder());
    if (sid == "epgshift") return ss(epgShift());
    if (sid == "private") return private_ ? "on" : "off";
    if (sid == "autostart") return autostart_on() ? "on" : "off";
    if (sid == "layout" || sid == "menusize" || sid == "previewsize" || sid == "previewside") {
        auto* self = const_cast<Backend*>(this);
        return sid == "layout"        ? ss(self->layout())
               : sid == "menusize"    ? ss(self->menuSize())
               : sid == "previewsize" ? ss(self->previewSize())
                                      : ss(self->previewSide());
    }
    if (sid == "groupby") return ss(groupBy());
    if (sid == "grouporder") return ss(groupOrder());
    auto it = pref_cache_.find(sid);
    if (it != pref_cache_.end()) return it->second;
    const prefs::Setting* st = prefs::by_id(sid);
    std::string v = ss_get("armchair/pref_" + sid, st ? st->def : "");
    if (st && !st->choices.empty()) {
        bool ok = false;
        for (const auto& c : st->choices)
            if (c.first == v) ok = true;
        if (!ok) v = st->def;
    }
    pref_cache_[sid] = v;
    return v;
}
void forget_prefs() const {
    pref_cache_.clear();
}
Settings& settings() {
    return store_;
}
