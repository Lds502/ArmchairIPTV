// Films and shows (internals)
// Part of class Backend (qt/backend.h): this file is included inside the class body, so it holds members, not a class of its own.

// ---- films and shows: internals ----
inline static const std::vector<std::pair<std::string, std::string>> VOD_SORTS{
    {"added", "Provider's order"}, {"rating", "Rating, best first"}, {"year", "Year, newest first"}, {"name", "Name, A to Z"}};
std::string vod_cat_, vod_sort_ = "added", detail_id_, series_, series_trailer_raw_, backdrop_src_;
Json detail_ = Json::object(), detail_raw_ = Json::object(), series_id_, series_item_;
std::map<std::string, Json> detail_cache_;
std::vector<Json> eps_;
int eps_start_ = 0, eps_found_ = -1;
std::optional<std::pair<std::string, Json>> cont_pending_, cont_item_;
std::string cont_moved_;
double resume_at_ = 0;
bool play_private_ = false;
std::unique_ptr<lib::ResumeStore> resume_;
std::unique_ptr<lib::ContinueList> cont_movies_, cont_shows_;
std::unique_ptr<lib::ShowState> show_state_;
std::unique_ptr<QtHttp> art_http_;
std::unique_ptr<ArtCache> art_;

static Json cat_row(const std::string& id, const std::string& name) {
    Json c = Json::object();
    c.set("id", Json(id));
    c.set("name", Json(name));
    return c;
}
static std::string sort_label(const std::string& mode) {
    for (const auto& s : VOD_SORTS)
        if (s.first == mode) return s.second;
    return "";
}
static std::string upper_ascii(std::string s) {
    for (auto& c : s)
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);
    return s;
}
static std::string ext_of(const Json& r) {
    const Json e = r.get("ext");
    return e.truthy() ? py_str(e) : std::string();
}
static Json without_fav(const Json& item) {
    Json o = Json::object();
    const Json c = item;
    for (const auto& kv : c.members())
        if (kv.first != "fav") o.set(kv.first, kv.second);
    return o;
}
static std::string strip_parens(const std::string& s) {  // re.sub(r"\s*\([^)]*\)", "", s)
    std::string out;
    for (size_t i = 0; i < s.size();) {
        if (s[i] == '(') {
            size_t close = s.find(')', i);
            if (close != std::string::npos) {
                while (!out.empty() && (out.back() == ' ' || out.back() == '\t')) out.pop_back();
                i = close + 1;
                continue;
            }
        }
        out += s[i++];
    }
    return out;
}
static double wall_now() {
    return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
}
std::string vod_name(const std::string& name) const {
    auto extra = prefs::parse_prefixes(ss_get("armchair/pref_vodprefixes", ""));
    return extra.empty() ? name : prefs::clean_with(name, extra);
}
lib::ResumeStore& resume_store() {
    if (!resume_) {
        resume_ = std::make_unique<lib::ResumeStore>(store_);
        resume_->priv = [this] { return private_; };
    }
    return *resume_;
}
lib::ContinueList& continue_list(const std::string& section) {
    bool movies = section == "movies" || section == "movie";
    auto& p = movies ? cont_movies_ : cont_shows_;
    if (!p) {
        p = std::make_unique<lib::ContinueList>(store_, movies ? "movies" : "shows");
        p->priv = [this] { return private_; };
    }
    return *p;
}
lib::ShowState& show_state() {
    if (!show_state_) {
        show_state_ = std::make_unique<lib::ShowState>(store_);
        show_state_->priv = [this] { return private_; };
    }
    return *show_state_;
}

// the categories with the groups private viewing hides taken out
std::vector<Json> with_rec(const std::vector<Json>& cats_in, const std::string& section) const {
    std::vector<Json> cats;
    for (const auto& c : cats_in)
        if (py_str(c.get("id")) != REC_ID) cats.push_back(c);
    if ((section == "movies" || section == "shows") && private_) {
        std::vector<Json> out;
        for (const auto& c : cats) {
            std::string id = py_str(c.get("id"));
            if (id == FAV_ID && pref("privfav") != "on") continue;
            if (id == CONT_ID && pref("privcont") != "on") continue;
            out.push_back(c);
        }
        return out;
    }
    if ((section != "movies" && section != "shows") || pref("recommend") != "on") return cats;
    for (size_t i = 0; i < cats.size(); i++)
        if (py_str(cats[i].get("id")) == CONT_ID) {
            Json r = Json::object();
            r.set("id", Json(std::string(REC_ID)));
            r.set("name", Json("Recommended for you"));
            cats.insert(cats.begin() + static_cast<long>(i) + 1, r);
            break;
        }
    return cats;
}
// the group Movies and Shows open on: Continue watching; where it is hidden, the first of the provider's own
static int lead(const std::vector<Json>& cats) {
    for (size_t i = 0; i < cats.size(); i++)
        if (py_str(cats[i].get("id")) == CONT_ID) return static_cast<int>(i);
    int n = 0;
    for (const auto& c : cats) {
        std::string id = py_str(c.get("id"));
        if (id == ALL_ID || id == FAV_ID || id == CONT_ID || id == REC_ID) n++;
    }
    return static_cast<int>(cats.size()) > n ? n : 0;
}
static ItemList item_list(std::vector<Json> rows, const std::vector<Json>& favids, const std::string& sort, bool imdb = false) {
    std::set<std::string> fav;
    for (const auto& id : favids) fav.insert(id.dump());
    rows = sort_vod(std::move(rows), sort, imdb);
    for (auto& r : rows) r.set("fav", Json(fav.count(r.get("id").dump()) > 0));
    return ItemList(std::move(rows));
}
// With IMDb ratings on: each row gets "imdbr", IMDb's rating for it ("" when it has none), found from the title list on this device
// and from what TMDB said before (no web requests; a title the list cannot place counts as unrated). Sorting by rating and the
// recommendations' "only rated" setting then use this instead of the provider's rating.
static void imdb_prerate(std::vector<Json>& rows, const std::string& rpath, const std::string& tpath, const std::string& spath) {
    imdb::Ratings ratings(rpath);
    imdb::Titles titles(tpath);
    const bool have_titles = titles.have();
    const auto saved = imdb::load_saved(spath);
    for (auto& r : rows) {
        if (r.has("imdbr")) continue;
        std::string out;
        try {
            std::string tt;
            auto [title, ty] = tmdb::search_title(Json(py_str(or_(r.get("name"), Json("")))));
            std::optional<long long> year;
            std::string y = cp_prefix(py_str(or_(r.get("year"), Json(""))), 4);
            if (y.size() == 4 && std::all_of(y.begin(), y.end(), [](char ch) { return ch >= '0' && ch <= '9'; })) year = std::stoll(y);
            auto f = saved.find(ItemModel::key_of(r));  // what a film page settled, or TMDB said, comes first
            if (f != saved.end() && f->second != "-") tt = f->second;
            if (have_titles && tt.empty())
                tt = titles.match(py_str(r.get("kind")) != "movie", title, year ? year : ty, py_float(or_(r.get("rating"), Json(0))).value_or(0.0), &ratings);
            if (!tt.empty())
                if (auto v = ratings.rating(tt); v && *v > 0) out = fmt_printf("%.1f", *v);
        } catch (const std::exception&) {
        }
        r.set("imdbr", Json(out));
    }
}
static std::vector<Json> sort_vod(std::vector<Json> rows, const std::string& mode, bool imdb = false) {
    auto num = [](const Json& v) {
        auto f = py_float(Json(py_str(v)));
        return f ? *f : -1.0;
    };
    if (mode == "rating") {
        const char* field = imdb ? "imdbr" : "rating";  // (IMDb's, when that is on; a title without one comes last)
        std::stable_sort(rows.begin(), rows.end(), [&](const Json& a, const Json& b) { return -num(a.get(field)) < -num(b.get(field)); });
    }
    else if (mode == "year")
        std::stable_sort(rows.begin(), rows.end(),
                         [&](const Json& a, const Json& b) { return -num(a.get("year")) < -num(b.get("year")); });
    else if (mode == "name")
        std::stable_sort(rows.begin(), rows.end(), [](const Json& a, const Json& b) {
            return py_lower(py_str(or_(a.get("name"), Json("")))) < py_lower(py_str(or_(b.get("name"), Json(""))));
        });
    return rows;
}
QVariantList resume_choices(const std::string& url) {
    Json e = resume_store().get(url);
    if (!e.is_object() || num_of(e.get("pos")) < 35.0) return {};
    std::string c = lib::clock(static_cast<double>(static_cast<long long>(num_of(e.get("pos")))));
    QVariantList out;
    for (auto& kv :
         {std::make_pair("resume", "Continue from " + c), std::make_pair("start", std::string("Play from the beginning"))}) {
        QVariantMap m;
        m["id"] = QString(kv.first);
        m["label"] = qs(kv.second);
        out.push_back(m);
    }
    return out;
}
void publish_detail() {
    Json d = detail_raw_;
    std::string src = d.get("backdrop").truthy() ? py_str(d.get("backdrop")) : "";
    backdrop_src_ = src;
    std::string local = !src.empty() && art_ ? art_->local(src, "backdrop") : "";
    d.set("backdrop", Json(local.empty() ? std::string() : plat::file_url(local)));
    if (!src.empty() && local.empty() && art_) art_->request(src, "backdrop");
    detail_ = d;
    emit detailChanged();
}
void on_art(const std::string& url, const std::string& kind, const std::string& path) {
    if (kind == "poster")
        items.artReady(url);
    else if (kind == "backdrop" && url == backdrop_src_) {
        detail_.set("backdrop", Json(plat::file_url(path)));
        emit detailChanged();
    }
}
void setup_art() {
    art_http_ = std::make_unique<QtHttp>();
    const char* env = std::getenv("ARMCHAIR_ART");
    std::string folder = env && *env ? std::string(env) : app_dir() + "/art";
    art_ = std::make_unique<ArtCache>(
        folder,
        [this](const std::string& u, const std::string& k, const std::string& p) {
            post([this, u, k, p] { on_art(u, k, p); });
        },
        12, nullptr, [](const std::string& t) { log_line(t); }, art_http_.get());
    items.set_art(art_.get());
    items.namer = [this](const std::string& n) { return vod_name(n); };
}
// the episodes with your removed words gone, and the show's name and "S01E01 -" that many providers put in front dropped
std::vector<Json> tidy_episode_titles(const Json& eps) const {
    std::string series = vod_name(series_);
    static const std::regex lead_re(R"(^.*?\bS\d{1,3}\s*E\d{1,4}\b\s*(?:-|\xE2\x80\x93|:)*\s*)", std::regex::icase);
    static const std::regex only_re(R"(S\d{1,3}\s*E\d{1,4})", std::regex::icase);
    std::vector<Json> out;
    for (const auto& e : eps.items()) {
        std::string raw = py_str(or_(e.get("title"), Json("")));
        std::string t = vod_name(raw);
        if (!series.empty() && py_lower(t).compare(0, py_lower(series).size(), py_lower(series)) == 0 &&
            py_lower(t).size() >= py_lower(series).size()) {
            t = from_cps(to_cps(t), cp_len(series));
            size_t i = 0;  // .lstrip(" -\u2013:")
            while (i < t.size()) {
                if (t[i] == ' ' || t[i] == '-' || t[i] == ':')
                    i++;
                else if (t.compare(i, 3, "\xE2\x80\x93") == 0)
                    i += 3;
                else
                    break;
            }
            t = t.substr(i);
        }
        std::smatch m;
        if (std::regex_search(t, m, lead_re)) {
            std::string t2 = t.substr(0, 0) + m.suffix().str();
            if (!py_strip(t2).empty()) t = t2;
        }
        t = py_strip(t);
        if (std::regex_match(t, only_re) || py_lower(t) == "episode " + py_str(e.get("num"))) t.clear();
        Json o = e;
        o.set("title", Json(t));
        o.set("raw_title", Json(raw));
        out.push_back(o);
    }
    return out;
}
// where each episode stopped ("stop"), whether it was watched to the end ("seen"); remembers which to open the list on
std::vector<Json> mark_episodes(const std::vector<Json>& eps, const Json& show_id) {
    lib::ShowState& st = show_state();
    lib::ResumeStore& res = resume_store();
    const auto cat = catalog();
    std::string show = py_str(show_id);
    bool has_last = st.has_last(show);
    std::string last = st.last_episode(show);
    std::vector<Json> out;
    int start = 0, found = -1;
    for (size_t i = 0; i < eps.size(); i++) {
        const Json& e = eps[i];
        Json r = res.get(cat->episode_url(e.get("id"), e.get("ext").is_string() ? e.get("ext").str() : ""));
        Json o = e;
        o.set("stop", Json(r.is_object() ? lib::clock(num_of(r.get("pos"))) : std::string()));
        o.set("seen", Json(!r.is_object() && st.is_seen(py_str(e.get("id")))));
        out.push_back(o);
        if (has_last && py_str(e.get("id")) == last) start = found = static_cast<int>(i);
    }
    eps_start_ = start;
    eps_found_ = found;
    return out;
}
static std::string ep_id_of(const std::string& url) {
    static const std::regex re(R"(/([^/?#]+?)(?:\.[A-Za-z0-9]+)?(?:[?#].*)?$)");
    std::smatch m;
    return std::regex_search(url, m, re) ? m[1].str() : std::string();
}
// the episode after the one playing, when this show's episodes are open and it has one: (address, title)
std::optional<std::pair<std::string, std::string>> next_episode_of(const Json& item) {
    if (last_url_.empty() || !catalog() || !series_item_.is_object() || py_str(series_item_.get("id")) != py_str(item.get("id")))
        return std::nullopt;
    Json e = lib::next_episode(eps_, ep_id_of(last_url_));
    if (!e.is_object()) return std::nullopt;
    try {
        char b[48];
        std::snprintf(b, sizeof b, " S%02lld", static_cast<long long>(e.get("season").number()));
        char c[32];
        std::snprintf(c, sizeof c, "E%02lld ", static_cast<long long>(e.get("num").number()));
        return std::make_pair(catalog()->episode_url(e.get("id"), ext_of(e)), series_ + b + c + py_str(e.get("title")));
    } catch (const std::exception&) {
        return std::nullopt;
    }
}
// the film or episode now playing: listed under Continue watching once it is worth resuming, taken off when finished
void note_continue(double pos, double dur) {
    if (!cont_item_) return;
    std::string sec = cont_item_->first;
    Json item = cont_item_->second;
    if (sec == "shows" && !last_url_.empty()) {
        item.set("_url", Json(last_url_));
        item.set("_ep", Json(last_title_));
    }
    lib::ContinueList& lst = continue_list(sec);
    bool finished = dur > 0 && (pos >= dur * 0.95 || dur - pos < 45.0);
    if (finished) {
        auto nxt = sec == "shows" ? next_episode_of(item) : std::nullopt;
        if (!nxt)
            lst.remove(item.get("id"));
        else if (cont_moved_ != nxt->first) {
            cont_moved_ = nxt->first;
            log_line("continue watching: finished an episode of '" + py_str(item.get("name")) + "', now on '" + nxt->second +
                     "'");
            Json moved = item;
            moved.set("_url", Json(nxt->first));
            moved.set("_ep", Json(nxt->second));
            lst.add(moved, wall_now());
        }
    } else if (pos >= 30.0) {
        bool listed = false;
        for (const auto& r : lst.items())
            if (py_eq(r.get("id"), item.get("id"))) {
                listed = true;
                break;
            }
        if (!listed)
            log_line("continue watching: added " + sec + " '" + py_str(item.get("name")) + "'" +
                     (private_ ? " (private viewing: not kept)" : ""));
        lst.add(item, wall_now());
    }
}
// an episode is playing: it is the one this show opens on next time, and it gets a tick once it is watched to the end
void note_show(double pos, double dur) {
    if (!cont_item_ || cont_item_->first != "shows" || last_url_.empty() || dur <= 0 || pos < 5.0) return;
    std::string ep = ep_id_of(last_url_);
    if (ep.empty()) return;
    lib::ShowState& st = show_state();
    st.note_last(py_str(cont_item_->second.get("id")), ep, wall_now());
    if (pos >= dur * 0.95 || dur - pos < 45.0) st.mark_seen(ep, wall_now());
}
// where a film or episode has got to, every ten seconds and when it stops
