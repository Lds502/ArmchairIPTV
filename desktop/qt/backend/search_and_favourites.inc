// Search and favourites (internals)
// Part of class Backend (qt/backend.h): this file is included inside the class body, so it holds members, not a class of its own.

// ---- search and favourites internals ----
struct Search {
    std::string q;
    std::vector<std::string> kinds;
    std::set<std::string> pending;
    std::map<std::string, std::vector<Json>> rows;
};
Search search_;
std::atomic<int> search_seq_{0};
std::mutex search_mx_;
std::vector<lib_ext> ext_;
static constexpr int NEWLIST_ROW = -103;
static std::string hhmm(double t) {
    std::time_t s = static_cast<std::time_t>(t);
    std::tm tm{};
    localtime_r(&s, &tm);
    char b[16];
    std::strftime(b, sizeof b, "%H:%M", &tm);
    return b;
}
static std::string weekday(double t) {
    std::time_t s = static_cast<std::time_t>(t);
    std::tm tm{};
    localtime_r(&s, &tm);
    char b[16];
    std::strftime(b, sizeof b, "%a", &tm);
    return b;
}
static Json head_row(const std::string& title, const std::string& sub, const std::string& kind) {
    Json r = Json::object();
    r.set("header", Json(true));
    r.set("title", Json(title));
    r.set("sub", Json(sub));
    r.set("kind", Json(kind));
    r.set("index", Json(-1));
    return r;
}
static Json line_row(const std::string& kind, int index, const std::string& icon, const std::string& title,
                     const std::string& sub, bool more = false) {
    Json r = Json::object();
    r.set("header", Json(false));
    if (more) r.set("more", Json(true));
    r.set("kind", Json(kind));
    r.set("index", Json(index));
    r.set("icon", Json(icon));
    r.set("title", Json(title));
    r.set("sub", Json(sub));
    return r;
}
// the results as one list: a header row per section, then its results
std::vector<Json> search_rows() {
    std::vector<Json> rows;
    if (search_.q.empty()) {
        std::vector<std::string> prev = keeps_searches() ? saved_searches() : std::vector<std::string>{};
        if (prev.empty()) return rows;
        rows.push_back(head_row("Previous searches", "", "recent"));
        for (size_t i = 0; i < prev.size(); i++) rows.push_back(line_row("recent", static_cast<int>(i), "", prev[i], ""));
        rows.push_back(line_row("clearrecent", -2, "", "Clear previous searches", "", true));
        return rows;
    }
    std::map<std::string, std::string> names{
        {"channels", "Channels"}, {"movies", "Movies"}, {"shows", "Shows"}, {"epg", "On the guide"}};
    for (const auto& kind : search_.kinds) {
        static const std::vector<Json> none;
        auto f = search_.rows.find(kind);
        const std::vector<Json>& found = f == search_.rows.end() ? none : f->second;
        bool many = search_.kinds.size() > 1;
        size_t shown = many ? std::min<size_t>(found.size(), 5) : found.size();
        // rows kept from the last letter typed stay on screen (with their old count) until the new ones arrive
        std::string state = (search_.pending.count(kind) && found.empty()) ? "searching..."
                            : !found.empty()                               ? std::to_string(found.size())
                                                                           : "none found";
        rows.push_back(head_row(names[kind], state, kind));
        for (size_t i = 0; i < shown; i++) {
            const Json& r = found[i];
            int ix = static_cast<int>(i);
            if (kind == "channels") {
                std::string sub;
                const Json* info = model.rows().epg(r.get("id"));
                if (info && info->get("now").truthy()) sub = "On now: " + py_str(info->get("now"));
                rows.push_back(line_row(
                    kind, ix, py_str(or_(r.get("icon"), Json(""))),
                    (r.get("num").truthy() ? py_str(r.get("num")) + "   " : std::string()) + py_str(r.get("name")), sub));
            } else if (kind == "epg") {
                double st = r.get("start").number(), sp = r.get("stop").number();
                std::string when = hhmm(st) + " - " + hhmm(sp), day = r.get("now").truthy() ? "On now" : weekday(st);
                const Json ch = r.get("channel");
                rows.push_back(line_row(kind, ix, py_str(or_(ch.get("icon"), Json(""))), py_str(r.get("title")),
                                        py_str(ch.get("name")) + "   \xE2\x80\xA2   " + day + " " + when));
            } else {
                rows.push_back(line_row(kind, ix, py_str(or_(r.get("icon"), Json(""))), py_str(r.get("name")),
                                        r.find("sub") ? py_str(r.get("sub")) : std::string()));
            }
        }
        if (found.size() > shown) {
            std::string low = names[kind];
            for (auto& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            rows.push_back(line_row(kind, -2, "", "Show all " + low, "", true));
        }
    }
    return rows;
}
// one row per list, ticked where the channel already is, and "New list with this channel"
std::vector<Json> fav_rows_for(const Json& ch) {
    Catalog* cat = catalog();
    std::vector<Json> rows;
    if (!cat) return rows;
    auto have = cat->fav_lists_of(ch);
    int i = 0;
    for (const auto& g : cat->fav_lists()) {
        Json r = Json::object();
        r.set("id", Json(i++));
        r.set("label", Json(Catalog::fav_label(g)));
        r.set("on", Json(std::find(have.begin(), have.end(), g) != have.end()));
        rows.push_back(r);
    }
    Json n = Json::object();
    n.set("id", Json(NEWLIST_ROW));
    n.set("on", Json(false));
    n.set("label", Json("New list with this channel\xE2\x80\xA6"));
    rows.push_back(n);
    return rows;
}
std::vector<Json> fav_rows() {
    return (!catalog() || !cur_ || vod_) ? std::vector<Json>{} : fav_rows_for(*cur_);
}
void fav_pick(int tid, Json ch) {
    Catalog* cat = catalog();
    if (!cat || !ch.is_object()) return;
    auto lists = cat->fav_lists();
    std::string msg;
    if (tid == NEWLIST_ROW) {
        std::string g = cat->fav_new("");
        bool on = !g.empty() && cat->fav_toggle_in(ch, g);
        msg = on ? "Added to " + Catalog::fav_label(g) : "Could not make a list";
    } else if (tid >= 0 && tid < static_cast<int>(lists.size())) {
        const std::string& g = lists[tid];
        bool on = cat->fav_toggle_in(ch, g);
        msg = std::string(on ? "Added to " : "Removed from ") + Catalog::fav_label(g);
    } else
        return;
    fav_sync();
    model.setFav(ch.get("id"), favs_.count(ch.get("id").dump()) > 0);
    emit toast(qs(msg));
    emit playerChanged();
}
void fav_sync() {  // keep the star on the channel rows right after a change
    Catalog* cat = catalog();
    if (!cat) return;
    favs_.clear();
    for (const auto& id : cat->favourite_ids()) favs_.insert(id.dump());
    emit favChanged();
}
// the players this machine has, to hand the stream to
static bool on_path(const std::string& prog) {
    const char* p = std::getenv("PATH");
    std::string path = p ? p : "";
    size_t a = 0;
    while (a <= path.size()) {
        size_t b = path.find(plat::PATH_LIST_SEP, a);
        if (b == std::string::npos) b = path.size();
        if (b > a && plat::can(path.substr(a, b - a) + "/" + prog, 'x')) return true;
        a = b + 1;
    }
    return false;
}
std::vector<lib_ext> external_list() {
    std::vector<lib_ext> out;
    auto which = [](const std::string& s) { return on_path(s); };
#ifdef _WIN32
    auto has_flatpak = [](const std::string&) { return false; };
#else
    auto has_flatpak = [](const std::string& app) {
        return std::system(("flatpak info " + app + " >/dev/null 2>&1").c_str()) == 0;
    };
#endif
    for (const auto& p : external_players(which, has_flatpak)) out.push_back({p.name, p.cmd});
    return out;
}
void open_external(int tid) {
    if (last_url_.empty() || tid < 0 || tid >= static_cast<int>(ext_.size())) return;
    const lib_ext& p = ext_[tid];
    QStringList args;
    for (size_t i = 1; i < p.cmd.size(); i++) args << qs(p.cmd[i]);
    args << qs(last_url_);
    if (!QProcess::startDetached(qs(p.cmd[0]), args)) {
        emit toast(qs("Could not start " + p.name));
        return;
    }
    log_line("external player: " + p.name + " for '" + last_title_ + "'");
    stopPlayback();  // the stream is only used once
    emit toast(qs("Opened in " + p.name));
}
