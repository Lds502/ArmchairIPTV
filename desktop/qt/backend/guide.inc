// The guide: how old it may get, refreshing it, checking extra links
// Part of class Backend (qt/backend.h): this file is included inside the class body, so it holds members, not a class of its own.

// ---- the guide: how old it may get, refreshing it, checking extra links ----
bool guide_started_ = false;
void guide_policy() {
    std::shared_ptr<Source> src = source_;
    if (!src || !src->guide) return;
    epg::XmltvGuide* x = src->guide.get();
    std::string mode = pref("guideauto");
    bool digits = !mode.empty() && std::all_of(mode.begin(), mode.end(), [](char c) { return c >= '0' && c <= '9'; });
    x->cache_ttl = digits ? std::stoi(mode) * 3600.0 : 6 * 3600.0;
    if (guide_started_) return;
    guide_started_ = true;
    auto age = x->cache_age();
    // a guide that is due (or "every start", or none yet) downloads now and the start-up screen waits for it, up to 45 s, or
    // until it is clicked
    if (!(mode == "start" || !age || *age > x->cache_ttl)) return;
    set_guide_hold(true);
    QTimer::singleShot(45000, this, [this] { set_guide_hold(false); });
    std::thread([this, src, x, mode, alive = alive_] {
        double t0 = mono();
        try {
            x->ensure_loaded(mode == "start");
            char b[32];
            std::snprintf(b, sizeof b, "%.1f", mono() - t0);
            log_line(std::string("guide updated at start (") + b + " s)");
        } catch (const std::exception& e) {
            log_line(std::string("guide update at start failed: ") + e.what());
        }
        post(alive, [this] { set_guide_hold(false); });
    }).detach();
}
void refresh_guide(bool clear) {
    std::shared_ptr<Source> src = source_;
    std::string row = clear ? "clearepg" : "refreshguide";
    if (!src || !src->guide) {
        guide_note_[row] = "No guide for this playlist";
        bump();
        emit toast("No guide to refresh for this playlist");
        return;
    }
    auto it = guide_note_.find(row);
    if (it != guide_note_.end() && it->second.size() >= 3 && it->second.compare(it->second.size() - 3, 3, "...") == 0)
        return;  // already running
    std::string msg = clear ? "Clearing the guide..." : "Refreshing the guide...";
    guide_note_[row] = msg;
    bump();
    emit toast(qs(msg));
    epg::XmltvGuide* x = src->guide.get();
    std::thread([this, src, x, clear, row, alive = alive_] {
        std::string note;
        bool ok = true;
        try {
            if (clear) x->clear_cache();
            x->ensure_loaded(true);
        } catch (const std::exception& e) {
            log_line(std::string("guide refresh failed: ") + e.what());
            note = "Failed: " + std::string(e.what()).substr(0, 60);
            ok = false;
        }
        std::time_t t = std::time(nullptr);
        std::tm tm{};
        localtime_r(&t, &tm);
        char b[16];
        std::strftime(b, sizeof b, "%H:%M", &tm);
        if (ok) note = std::string(clear ? "Cleared and fetched again at " : "Refreshed at ") + b;
        post(alive, [this, row, note, ok] {
            guide_note_[row] = note;
            if (ok) {
                model.clearEpg();
                emit toast("Guide refreshed");
            }
            bump();
        });
    }).detach();
}
void check_guide_links() {  // each extra guide link is asked whether it answers with a guide
    auto links = split_guide_links(ss_get("armchair/pref_epgextra", ""));
    if (links.empty()) {
        guide_note_["checkepg"] = "Add links above first";
        bump();
        return;
    }
    auto it = guide_note_.find("checkepg");
    if (it != guide_note_.end() && it->second.size() >= 3 && it->second.compare(it->second.size() - 3, 3, "...") == 0) return;
    guide_note_["checkepg"] = "Checking...";
    bump();
    auto http = http_factory_;
    std::thread([this, links, http, alive = alive_] {
        std::vector<std::string> bad;
        std::vector<std::string> report;
        auto h = http();
        for (size_t n = 0; n < links.size(); n++) {
            auto r = check_guide_link(links[n], *h);
            std::string shown = links[n].substr(0, links[n].find('?'));
            report.push_back(std::to_string(n + 1) + ": " + (r.first ? "ok" : "FAILED") + ": " + r.second + ": " + shown);
            if (!r.first) bad.push_back("link " + std::to_string(n + 1) + " " + r.second);
        }
        for (const auto& l : report) log_line("guide link " + l);
        std::string note;
        if (bad.empty())
            note = "All " + std::to_string(links.size()) + " answer";
        else {
            note = std::to_string(links.size() - bad.size()) + " of " + std::to_string(links.size()) + " answer; ";
            for (size_t i = 0; i < bad.size(); i++) note += (i ? "; " : "") + bad[i];
        }
        if (note.size() > 90) note = note.substr(0, 90);
        post(alive, [this, note] {
            guide_note_["checkepg"] = note;
            bump();
        });
    }).detach();
}
