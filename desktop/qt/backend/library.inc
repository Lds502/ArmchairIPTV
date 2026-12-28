// The library, recommendations, TMDB and the settings files (internals)
// Part of class Backend (qt/backend.h): this file is included inside the class body, so it holds members, not a class of its own.

// ---- the library, recommendations, TMDB and settings files: internals ----
struct Recording {
    std::string path, title;
    long long size = 0;
    double when = 0, mtime = 0;
    bool active = false;
};
static std::pair<std::string, double>
recording_title(const std::string& stem) {  // "BBC-One-HD-20261121-093100" -> ("BBC One HD", when)
    static const std::regex re(R"(^(.*?)-(\d{8})-(\d{6})$)");
    std::smatch m;
    auto plain = [&] {
        std::string s = stem;
        for (auto& c : s)
            if (c == '_' || c == '-') c = ' ';
        s = py_strip(s);
        return s.empty() ? stem : s;
    };
    if (!std::regex_match(stem, m, re)) return {plain(), 0.0};
    std::tm tm{};
    std::string d = m[2].str(), t = m[3].str();
    tm.tm_year = std::stoi(d.substr(0, 4)) - 1900;
    tm.tm_mon = std::stoi(d.substr(4, 2)) - 1;
    tm.tm_mday = std::stoi(d.substr(6, 2));
    tm.tm_hour = std::stoi(t.substr(0, 2));
    tm.tm_min = std::stoi(t.substr(2, 2));
    tm.tm_sec = std::stoi(t.substr(4, 2));
    tm.tm_isdst = -1;
    std::time_t when = std::mktime(&tm);
    std::string title = m[1].str();
    for (auto& c : title)
        if (c == '-') c = ' ';
    title = py_strip(title);
    return {title.empty() ? "Recording" : title, when == -1 ? 0.0 : static_cast<double>(when)};
}
std::vector<Recording> list_recordings(const std::string& folder, const std::string& active) const {
    static const std::set<std::string> types{".ts", ".mkv", ".mp4", ".mpg", ".mpeg", ".m2ts", ".avi", ".m4v"};
    std::vector<Recording> out;
    std::error_code ec;
    for (const auto& de : std::filesystem::directory_iterator(folder, ec)) {
        std::error_code e2;
        if (!de.is_regular_file(e2)) continue;
        std::string ext = de.path().extension().string();
        for (auto& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (!types.count(ext)) continue;
        auto ft = std::filesystem::last_write_time(de.path(), e2);
        if (e2) continue;
        double mtime = std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count() -
                       std::chrono::duration<double>(std::filesystem::file_time_type::clock::now() - ft).count();
        Recording r;
        r.path = de.path().string();
        auto tw = recording_title(de.path().stem().string());
        r.title = tw.first;
        r.size = static_cast<long long>(de.file_size(e2));
        r.mtime = mtime;
        r.when = tw.second > 0 ? tw.second : mtime;
        r.active = !active.empty() && r.path == active;
        out.push_back(r);
    }
    std::stable_sort(out.begin(), out.end(), [](const Recording& a, const Recording& b) { return a.mtime > b.mtime; });
    return out;
}
std::vector<Recording> old_recordings(int days) const {  // finished more than `days` ago (0 = all), never the one being made now
    double cutoff = wall_now() - days * 86400.0;
    std::vector<Recording> out;
    for (const auto& r : list_recordings(rec_dir(), rec_))
        if (!r.active && (days <= 0 || r.when < cutoff)) out.push_back(r);
    return out;
}
static std::string human_size(double n) {
    const char* units[] = {"B", "KB", "MB", "GB"};
    for (int i = 0; i < 4; i++) {
        if (n < 1024 || i == 3) {
            char b[32];
            std::snprintf(b, sizeof b, i < 2 ? "%.0f %s" : "%.1f %s", n, units[i]);
            return b;
        }
        n /= 1024;
    }
    return "";
}
static std::string day_text(double when) {
    double now = wall_now();
    std::time_t tw = static_cast<std::time_t>(when), tn = static_cast<std::time_t>(now),
                ty = static_cast<std::time_t>(now - 86400);
    std::tm a{}, b{}, c{};
    localtime_r(&tw, &a);
    localtime_r(&tn, &b);
    localtime_r(&ty, &c);
    char hm[16];
    std::strftime(hm, sizeof hm, "%H:%M", &a);
    auto same = [](const std::tm& x, const std::tm& y) {
        return x.tm_year == y.tm_year && x.tm_mon == y.tm_mon && x.tm_mday == y.tm_mday;
    };
    if (same(a, b)) return std::string("today ") + hm;
    if (same(a, c)) return std::string("yesterday ") + hm;
    char d[32];
    std::strftime(d, sizeof d, "%a %d %b ", &a);
    return std::string(d) + hm;
}
bool library_play(const std::string& mode, const std::string& ident, bool from_start) {
    lib::ResumeStore& store = resume_store();
    std::string title;
    bool web = ident.compare(0, 5, "http:") == 0 || ident.compare(0, 6, "https:") == 0;
    std::error_code ec;
    if (mode == "recordings") {
        if (!std::filesystem::is_regular_file(ident, ec)) {
            emit toast("That recording is gone");
            return false;
        }
        if (rec_ == ident) {
            emit toast("Still recording: stop it first");
            return false;
        }
        title = recording_title(std::filesystem::path(ident).stem().string()).first;
    } else {
        Json e = store.get(ident);
        if (!e.is_object()) return false;
        title = py_str(e.get("title"));
        if (!web && !std::filesystem::is_regular_file(ident, ec)) {
            emit toast("That recording is gone");
            store.remove(ident);
            return false;
        }
    }
    Json e = store.get(ident);
    zap_rows_.clear();
    zap_idx_ = -1;
    double at = from_start || !e.is_object() ? 0.0 : std::max(0.0, num_of(e.get("pos")) - 5.0);
    start_url(ident, title, true, at);
    return true;
}

// recommendations: what to watch next, from what you have watched
std::unique_ptr<rec::Taste> taste_;
std::string taste_pid_;
std::unique_ptr<rec::MetaCache> meta_c_;
std::shared_ptr<rec::MetaFetcher> meta_f_;  // one per playlist
std::set<std::string> taste_logged_;
std::string account_, library_, tmdb_note_;
bool tmdb_warned_ = false;
std::shared_ptr<tmdb::Tmdb> tmdb_;
std::shared_ptr<QtHttp> tmdb_http_;
bool rec_active() const {
    return pref("recommend") == "on" && !private_;
}
rec::Taste* taste() {
    if (!catalog()) return nullptr;
    std::string pid = catalog()->pid;
    if (!taste_ || taste_pid_ != pid) {
        taste_ = std::make_unique<rec::Taste>(store_, "armchair/taste_" + pid);
        taste_->allowed = [this] { return rec_active(); };
        taste_pid_ = pid;
    }
    return taste_.get();
}
rec::MetaCache& meta_cache() {
    if (!meta_c_) meta_c_ = std::make_unique<rec::MetaCache>(app_dir() + "/meta.json");
    return *meta_c_;
}
std::string meta_key(const std::string& kind, const Json& id) {
    return rec::MetaCache::key(catalog() ? catalog()->pid : std::string(), kind, id);
}
std::shared_ptr<rec::MetaFetcher> meta_fetcher() {
    if (!meta_f_) {
        meta_f_ = std::make_shared<rec::MetaFetcher>(
            [c = catalog()](const Json& item) {
                return py_str(item.get("kind")) == "series" ? c->series_meta(item) : c->vod_detail(item);
            },
            meta_cache(),
            [pid = catalog()->pid](const Json& it) {
                return rec::MetaCache::key(pid, it.get("kind").truthy() ? py_str(it.get("kind")) : "movie", it.get("id"));
            });
        meta_f_->on_idle = [this](int) { post([this] { on_recs_ready(); }); };
    }
    return meta_f_;
}
struct RecPlan {
    rec::Profile prof;
    std::set<std::pair<std::string, std::string>> seen;
    double minrating = 0;
    std::vector<std::string> cats;
    std::string pid;
    std::vector<Json> lost;
    std::shared_ptr<rec::MetaFetcher> fetcher;
    bool imdb = false;  // IMDb ratings are on: "only rated" goes by IMDb's rating
    std::string imdb_ratings, imdb_titles, imdb_saved;
};
RecPlan rec_plan(const std::string& sec) {  // everything the background work needs, read here on the window thread
    rec::Taste* t = taste();
    std::string kind = (sec == "movies" || sec == "movie") ? "movie" : "series";
    RecPlan p;
    p.fetcher = meta_fetcher();
    p.prof = t->profile(std::nullopt, kind);
    p.seen = t->seen();
    for (const auto& r : continue_list(sec).items()) p.seen.insert({py_str(r.get("kind")), py_str(r.get("id"))});
    auto f = py_float(Json(pref("recrating")));
    p.minrating = f ? *f : 0.0;
    p.cats = t->top_cats(kind);
    p.pid = catalog()->pid;
    if (pref("imdb") == "on" && imdb::Ratings(imdb_file()).have()) {
        p.imdb = true;
        p.imdb_ratings = imdb_file();
        p.imdb_titles = imdb_titles_file();
        p.imdb_saved = imdb_saved_file();
    }
    for (const auto& kv : t->missing_meta()) {
        Json o = Json::object();
        o.set("kind", Json(kv.first));
        o.set("id", Json(kv.second));
        p.lost.push_back(o);
    }
    return p;
}
// titles to suggest: from the categories you watch most (or, with none known, the provider's newest), best fit first
std::vector<Json> recommend_rows(Catalog& cat, const std::string& sec, const RecPlan& plan) {
    std::vector<Json> pool;
    for (const auto& cid : plan.cats) {
        auto v = cat.vod_items(sec, cid, 400);
        pool.insert(pool.end(), v.begin(), v.end());
    }
    if (pool.empty()) pool = cat.vod_items(sec, "", 600);
    else if (pool.size() < 150) {  // the categories you watch are small: add the provider's own list, so there is something to choose from
        auto more = cat.vod_items(sec, "", 600);
        pool.insert(pool.end(), more.begin(), more.end());
    }
    if (plan.imdb) imdb_prerate(pool, plan.imdb_ratings, plan.imdb_titles, plan.imdb_saved);  // IMDb's rating for the "only rated" setting
    rec::MetaCache& cache = meta_cache();
    std::string pid = plan.pid;
    const bool imdb_on = plan.imdb;
    auto meta_of = [&cache, pid, imdb_on](const Json& r) {
        Json m = cache.get(rec::MetaCache::key(pid, py_str(r.get("kind")), r.get("id")));
        std::vector<std::string> keys = rec::KEEP;
        keys.push_back("name");
        for (const auto& k : keys)
            if (r.get(k).truthy()) m.set(k, r.get(k));
        if (imdb_on && r.has("imdbr")) m.set("rating", r.get("imdbr"));  // with IMDb on, only IMDb's rating counts towards the score
        return m;
    };
    if (!rec::has_taste(plan.prof)) {
        // what you watched has no genre or cast on record yet: ask the provider about it, and suggest nothing meanwhile
        log_line("recommendations: no genre or cast known for what you watched yet; asking the provider about " +
                 std::to_string(plan.lost.size()) + " titles");
        plan.fetcher->submit(plan.lost);
        return {};
    }
    auto ranked = rec::rank(pool, plan.prof, plan.seen, meta_of, 80, plan.minrating, plan.imdb ? "imdbr" : "rating");
    plan.fetcher->submit(ranked.second);
    log_line("recommendations (" + sec + "): from " + std::to_string(pool.size()) + " titles in " +
             std::to_string(plan.cats.size()) + " categories; " + std::to_string(ranked.second.size()) + " still unknown");
    return ranked.first;
}
std::string rec_empty_text() {  // why "Recommended for you" has nothing in it
    if (private_) return "Private viewing is on: nothing is suggested or learned";
    rec::Taste* t = taste();
    if (!t) return "Nothing to suggest yet";
    int have = static_cast<int>(t->seen().size());
    if (have < rec::MIN_TITLES)
        return "Watch " + std::to_string(rec::MIN_TITLES - have) + " more films or shows to get suggestions (" +
               std::to_string(have) + " of " + std::to_string(rec::MIN_TITLES) + " so far)";
    return "Nothing new to suggest right now";
}
void refresh_rec_cats() {  // show or hide the Recommended entry now
    if (section_ != "movies" && section_ != "shows") return;
    auto it = sec_cats_.find(section_);
    if (it == sec_cats_.end()) return;
    auto cats = with_rec(it->second, section_);
    bool same = cats.size() == cats_.size();
    for (size_t i = 0; same && i < cats.size(); i++)
        if (py_str(cats[i].get("id")) != py_str(cats_[i].get("id"))) same = false;
    if (!same) {
        cats_ = cats;
        emit categoriesChanged();
    }
}
void reload_rec_if_shown() {
    if (vod_cat_ == REC_ID && rec_active() && (section_ == "movies" || section_ == "shows") && catalog())
        loadCategory(qs(REC_ID));
}
void on_recs_ready() {  // the background look-ups finished: learn from them, redraw the list on screen
    rec::Taste* t = taste();
    if (t) {
        rec::MetaCache& c = meta_cache();
        t->fill_meta([this, &c](const std::string& kind, const Json& id) { return c.get(meta_key(kind, id)); });
    }
    refresh_rec_cats();
    reload_rec_if_shown();
}
// the film or show now playing counts towards your taste, by how far you got; nothing is kept in private viewing or with
// recommendations off
void note_taste(double pos, double dur, bool force) {
    if (!cont_item_ || pos < 30.0 || !rec_active()) return;
    rec::Taste* t = taste();
    if (!t) return;
    const Json item = cont_item_->second;
    std::string kind = py_str(item.get("kind")) == "series" ? "series" : "movie";
    Json meta = Json::object();
    std::vector<std::string> keys = rec::KEEP;
    keys.push_back("name");
    for (const auto& k : keys) meta.set(k, item.find(k) ? item.get(k) : Json(""));
    std::string dkey = py_str(item.get("kind")) + "|" + item.get("id").dump();
    Json extras[2] = {detail_cache_.count(dkey) ? detail_cache_[dkey] : Json::object(),
                      meta_cache().get(meta_key(kind, item.get("id")))};
    for (const auto& ex : extras)
        for (const auto& k : rec::KEEP)
            if (!meta.get(k).truthy() && ex.get(k).truthy()) meta.set(k, ex.get(k));
    std::string ep = kind == "series" ? last_url_ : "";
    std::string cat = (vod_cat_.empty() || vod_cat_ == ALL_ID || vod_cat_ == FAV_ID || vod_cat_ == CONT_ID || vod_cat_ == REC_ID)
                          ? ""
                          : vod_cat_;
    if (!cat.empty()) {  // opened from a search or elsewhere: the list on screen is not where it belongs
        bool found = false;
        for (int i = 0; i < std::min(items.rowCount(), 6000); i++) {
            const Json* r = items.row(i);
            if (r && py_eq(r->get("id"), item.get("id"))) {
                found = true;
                break;
            }
        }
        if (!found) cat.clear();
    }
    bool was = t->ready();
    t->record(kind, item.get("id"), meta, dur > 0 ? pos / dur : std::min(0.9, pos / 3600.0), ep, cat, std::nullopt, force);
    std::string lk = kind + "|" + py_str(item.get("id"));
    if (!taste_logged_.count(lk)) {
        taste_logged_.insert(lk);
        log_line("recommendations: learning from " + kind + " '" + py_str(item.get("name")) + "' (" +
                 std::to_string(t->seen().size()) + " of " + std::to_string(rec::MIN_TITLES) + " counted)");
    }
    if (!was && t->ready()) {
        emit toast("Recommended for you has enough to suggest from now");
        reload_rec_if_shown();
    }
    if (!rec::has_facets(meta)) {
        Json o = Json::object();
        o.set("kind", Json(kind));
        o.set("id", item.get("id"));
        o.set("ext", item.find("ext") ? item.get("ext") : Json(""));
        meta_fetcher()->submit({o});
    }
}

// TMDB: what the provider leaves out
std::string tmdb_key() const {
    return py_strip(ss_get("armchair/pref_tmdbkey", ""));
}
std::shared_ptr<tmdb::Tmdb> tmdb_client(const std::string& part = "") {
    if (pref("tmdb") != "on" || (!part.empty() && pref("tmdb" + part) != "on")) return nullptr;
    std::string key = tmdb_key();
    if (key.empty()) return nullptr;
    if (!tmdb_ || tmdb_->key != key || tmdb_->lang != pref("tmdblang")) {
        if (!tmdb_http_) tmdb_http_ = std::make_shared<QtHttp>();
        tmdb_ = std::make_shared<tmdb::Tmdb>(key, pref("tmdblang"), app_dir() + "/tmdb", nullptr, nullptr, tmdb_http_.get());
    }
    return tmdb_;
}
// ---- IMDb ratings (core/imdb.h): IMDb's free ratings and title lists, downloaded by this app and kept small on disk
void imdb_reset() {  // what was looked up no longer holds (the setting changed, or the files did): the posters ask again
    imdb_asked_.clear();
    items.imdb_rating.clear();
    {
        std::lock_guard<std::mutex> lk(imdb_mx_);
        imdb_jobs_.clear();
        imdb_slow_.clear();
        imdb_saved_.clear();
        imdb_saved_loaded_ = false;
    }
    items.imdb_on = pref("imdb") == "on";
    items.ratingsChanged();
    imdb_rev_++;
    emit imdbChanged();
}
std::string imdb_note_;
bool imdb_busy_ = false, imdb_tried_ = false;
std::string imdb_file() const {
    return app_dir() + "/imdb_ratings.bin";
}
std::string imdb_titles_file() const {
    return app_dir() + "/imdb_titles.bin";
}
std::string imdb_saved_file() const {  // what TMDB answered for titles the list could not place
    return app_dir() + "/imdb_found.tsv";
}
std::string imdb_status() const {
    if (!imdb_note_.empty()) return imdb_note_;
    imdb::Ratings r(imdb_file());
    if (!r.have()) return "Not downloaded yet. Enter downloads it";
    double age = r.age(static_cast<double>(std::time(nullptr)));
    int days = age > 0 ? static_cast<int>(age / 86400) : 0;
    imdb::Titles t(imdb_titles_file());
    return std::to_string(r.count()) + " ratings" + (t.have() ? ", " + std::to_string(t.count()) + " names" : ", no title list yet") + ", " +
           (days == 0 ? "updated today" : "updated " + std::to_string(days) + " days ago");
}
void imdb_update() {
    if (imdb_busy_) return;
    imdb_busy_ = true;
    imdb_note_ = "Downloading the ratings...";
    bump();
    const std::string path = imdb_file(), tpath = imdb_titles_file(), spath = imdb_saved_file();
    workers_.run([this, path, tpath, spath] {
        std::string err;
        bool saved = false;  // the ratings are in place, whatever happens to the title list
        try {
            QtHttp http;
            HttpRequest rq;
            rq.url = imdb::URL;
            rq.headers = {{"User-Agent", "ArmchairIPTV"}};
            rq.connect_timeout = 15;
            rq.read_timeout = 60;
            HttpResponse resp = http.send(rq);
            imdb::Builder b;
            if (resp.status != 200) {
                err = "IMDb answered " + std::to_string(resp.status);
            } else if (!imdb::read_gz(resp.body, b)) {
                err = "the IMDb file did not unpack";
            } else {
                b.finish();
                resp.body = std::string();
                err = imdb::save_ratings(b, path);
                saved = err.empty();
            }
            if (saved) {
                imdb::forget_misses(spath);  // a new list may place what TMDB could not; the ones it did place stay
                // the title list is big (every title IMDb has): read as it arrives, only films and shows with a rating are kept
                imdb::TitleBuilder tb(b.votes);
                imdb::GzFeed gz;
                HttpRequest tq;
                tq.url = imdb::TITLES_URL;
                tq.headers = {{"User-Agent", "ArmchairIPTV"}};
                tq.connect_timeout = 15;
                tq.read_timeout = 60;
                tq.on_chunk = [&](const char* p, size_t n) { return gz.feed(p, n, tb); };
                auto last = std::make_shared<int>(-1);
                tq.on_data = [this, last](long long got, long long total) {
                    int shown = total > 0 ? static_cast<int>(got * 100 / total) : static_cast<int>(got >> 20);
                    if (shown == *last) return;
                    *last = shown;
                    std::string note = total > 0 ? "Loading IMDb names... " + std::to_string(shown) + "%"
                                                 : "Loading IMDb names... " + std::to_string(shown) + " MB";
                    post([this, note] {
                        if (!imdb_busy_) return;
                        imdb_note_ = note;
                        bump();
                    });
                };
                post([this] {
                    imdb_note_ = "Loading IMDb names... 0%";
                    bump();
                });
                HttpResponse tr = http.send(tq);
                if (tr.status != 200) err = "the ratings are in, but IMDb's title list answered " + std::to_string(tr.status);
                else if (!gz.done()) err = "the ratings are in, but IMDb's title list ended early";
                else {
                    std::string e = imdb::save_titles(tb, tpath);
                    if (!e.empty()) err = "the ratings are in, but " + e;
                }
            }
        } catch (const std::exception& e) {
            err = std::string("Can't download the IMDb lists: ") + e.what();
        }
        post([this, err, saved] {
            imdb_busy_ = false;
            imdb_note_ = err;
            if (!err.empty()) log_line("IMDb: " + err);
            detail_cache_.clear();  // pages seen before the files arrived are made again
            if (saved) imdb_reset();
            bump();
            if (saved && !detail_id_.empty() && detail_index_ >= 0) loadDetail(detail_index_);
        });
    });
}
void imdb_maybe_update() {  // on: get the files when they are not here, and renew them when a month old (once a run)
    if (pref("imdb") != "on" || imdb_busy_ || imdb_tried_) return;
    imdb::Ratings r(imdb_file());
    double age = r.have() ? r.age(static_cast<double>(std::time(nullptr))) : -1;
    if (r.have() && imdb::Titles(imdb_titles_file()).have() && age < imdb::STALE) return;
    imdb_tried_ = true;
    imdb_update();
}
void tmdb_problem(const std::string& what) {  // TMDB trouble never stops the screen from showing what the provider sent
    log_line("TMDB: " + what);
    if (!tmdb_warned_) {
        tmdb_warned_ = true;
        emit toast(qs(what));
    }
}
void tmdb_changed() {  // a TMDB setting changed: what was filled in no longer holds
    tmdb_note_.clear();
    tmdb_warned_ = false;
    detail_cache_.clear();
    tmdb_.reset();
    bump();
    if (!detail_id_.empty() && detail_index_ >= 0) loadDetail(detail_index_);
}
int detail_index_ = -1;
static Json merged(const Json& a, const Json& b) {
    Json o = a;
    const Json bc = b;
    for (const auto& kv : bc.members()) o.set(kv.first, kv.second);
    return o;
}
// the episodes of `item` with TMDB's descriptions laid in; runs in a worker, so it may take a moment
Json tmdb_episodes(const std::shared_ptr<tmdb::Tmdb>& c, const std::string& mode, const Json& item, const Json& eps,
                   std::string& problem) {
    if (!c || !eps.is_array() || eps.size() == 0) return eps;
    try {
        std::string y = item.get("year").truthy() ? cp_prefix(py_str(item.get("year")), 4) : "";
        std::optional<long long> year;
        if (!y.empty() && std::all_of(y.begin(), y.end(), [](char ch) { return ch >= '0' && ch <= '9'; })) year = std::stoll(y);
        std::set<long long> ss_;
        for (const auto& e : eps.items()) ss_.insert(static_cast<long long>(num_of(or_(e.get("season"), Json(0)))));
        auto got = c->for_episodes(or_(item.get("name"), Json("")), year, std::vector<long long>(ss_.begin(), ss_.end()),
                                   item.get("tmdb"));
        tmdb::Seasons seasons;
        {
            const Json gj = got;
            for (const auto& skv : gj.members()) {
                const Json inner = skv.second;
                for (const auto& nkv : inner.members()) seasons[std::stoll(skv.first)][std::stoll(nkv.first)] = nkv.second;
            }
        }
        Json out = Json::array();
        for (const auto& e : tmdb::merge_episodes(eps.items(), seasons, mode)) out.push(e);
        return out;
    } catch (const std::exception& e) {
        problem = e.what();
        return eps;
    }
}
void run_tmdb_check() {
    std::string key = tmdb_key();
    if (key.empty()) {
        tmdb_note_ = "Enter a key first";
        bump();
        return;
    }
    tmdb_note_ = "Checking...";
    bump();
    std::string lang = pref("tmdblang");
    workers_.run([this, key, lang] {
        QtHttp http;
        tmdb::Tmdb t(key, lang, "", nullptr, nullptr, &http);
        std::string bad = t.check();
        post([this, bad] {
            tmdb_note_ = bad.empty() ? "The key works" : bad;
            bump();
        });
    });
}
void refresh_account() {
    const auto cat = catalog();
    if (!cat) return;
    account_ = "Checking...";
    bump();
    std::shared_ptr<Source> src = source_;
    workers_.run([this, src] {
        Json info = Json::object();
        try {
            info = src->client()->account_info();
        } catch (const std::exception&) {
            info = Json::object();
        }
        std::string text = prefs::describe_account(info, wall_now());
        post([this, text] {
            account_ = text;
            bump();
        });
    });
}
void run_library_check() {
    const auto cat = catalog();
    if (!cat) return;
    library_ = "Checking... (this can take a minute)";
    bump();
    std::shared_ptr<Source> src = source_;
    workers_.run([this, src] {
        std::string text;
        try {
            text = prefs::describe_library(src->catalog->library_check());
        } catch (const std::exception& e) {
            text = std::string("The check failed: ") + e.what();
        }
        post([this, text] {
            library_ = text;
            bump();
        });
    });
}
// Clear history: what was watched in the chosen time, everywhere it is kept
void clear_history() {
    const auto cat = catalog();
    if (!cat || !source_ || !source_->hist) {
        emit toast("Nothing to clear");
        return;
    }
    int secs = static_cast<int>(std::stoll(clear_range_));
    int n = 0;
    try {
        for (const auto& kv : clear_recent(store_, store_, *source_->hist, secs)) n += kv.second;
    } catch (const std::exception& e) {
        emit toast(qs(std::string("Could not clear it: ") + e.what()));
        return;
    }
    try {
        for (const char* sec : {"movies", "shows"}) n += continue_list(sec).clear(secs, wall_now());
        n += resume_store().clear(secs, wall_now());
        n += show_state().clear(secs, wall_now());
        if (rec::Taste* t = taste()) n += t->clear(secs);
    } catch (const std::exception& e) {
        log_line(std::string("could not clear all of the history: ") + e.what());
    }
    refresh_rec_cats();
    emit toast(n ? qs("Cleared " + std::to_string(n) + " item" + (n != 1 ? "s" : "")) : "There was nothing to clear");
    guide_note_["clearhist"] = n ? "Cleared " + std::to_string(n) + " item" + (n != 1 ? "s" : "") + "  \xE2\x9C\x93"
                                 : "Nothing to clear here  \xE2\x9C\x93";
    bump();
    QTimer::singleShot(6000, this, [this] {
        if (guide_note_.erase("clearhist")) bump();
    });
    if (n) {
        if (cat_ == RECENT_ID) set_rows(cat->channels(Json(std::string(RECENT_ID))));
        if ((vod_cat_ == CONT_ID || vod_cat_ == REC_ID) && (section_ == "movies" || section_ == "shows"))
            loadCategory(qs(vod_cat_));  // the list on screen is stale now
    }
}

// the settings file: export and import
// Settings, System, Reset everything: the first Enter asks, the second (within 8 seconds) erases every saved value (settings,
// playlists, favourites, history), the files kept in the app folder (not the log), and starts the program again as new.
// Recordings are not touched.
void wipe_everything() {
    if (!wipe_armed_) {
        wipe_armed_ = true;
        guide_note_["wipeall"] = "Press Enter again to erase everything";
        bump();
        QTimer::singleShot(8000, this, [this] {
            wipe_armed_ = false;
            if (guide_note_.erase("wipeall")) bump();
        });
        return;
    }
    log_line("reset everything: erasing the saved values and the files in " + app_dir());
    shutting_down_ = true;
    if (!rec_.empty()) stop_recording("Recording stopped");
    for (const auto& k : store_.keys()) store_.remove(k);
    store_.sync();
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(app_dir(), ec)) {
        if (e.path().filename() == "armchair.log") continue;
        std::filesystem::remove_all(e.path(), ec);
    }
    QString exe = qEnvironmentVariable("APPIMAGE");  // an AppImage's own file, not the copy it unpacked itself to
    if (exe.isEmpty()) exe = QCoreApplication::applicationFilePath();
    QStringList args = QCoreApplication::arguments();
    if (!args.isEmpty()) args.removeFirst();
    QProcess::startDetached(exe, args);
    std::fflush(nullptr);
    std::_Exit(0);  // not a clean quit: that would write some values back
}
bool wipe_armed_ = false;
// Settings, System, Reset all settings: the first Enter asks, the second (within 8 seconds) puts every setting back. Nothing else
// is erased.
void reset_all_settings() {
    if (!reset_armed_) {
        reset_armed_ = true;
        guide_note_["resetall"] = "Press Enter again to reset all settings";
        bump();
        QTimer::singleShot(8000, this, [this] {
            reset_armed_ = false;
            if (guide_note_.erase("resetall")) bump();
        });
        return;
    }
    reset_armed_ = false;
    guide_note_.erase("resetall");
    resetSettings(QStringLiteral("all"));
    emit toast("Every setting is back to how a new install has it");
    bump();
}
bool reset_armed_ = false;
// a folder as it is shown: ~ for the home folder on Linux, the whole path with backslashes on Windows
static std::string shown_path(const std::string& p) {
#ifdef _WIN32
    return plat::native_path(p);
#else
    return prefs::tidy_path(p, home_dir());
#endif
}
static std::string settings_file() {
    const char* e = std::getenv("ARMCHAIR_SETTINGS_FILE");
    return e && *e ? std::string(e) : home_dir() + "/ArmchairIPTV-settings.json";
}
std::vector<prefs::Setting> setting_rows() const {  // every setting kept as a value (not an action), custom theme included
    static const std::set<std::string> skip{"private", "clearhist", "autostart", "recdir",
                                            "pinned",  "tmdbkey",   "exportkey", "logosdir"};
    std::vector<prefs::Setting> out;
    std::set<std::string> seen_secs;
    for (const auto& s : prefs::SETTINGS) {
        if (!seen_secs.insert(s.section).second) continue;
        for (const auto& st : prefs::rows_for(s.section))
            if ((st.kind == "choice" || st.kind == "toggle" || st.kind == "text") && !skip.count(st.id)) out.push_back(st);
    }
    return out;
}
void export_settings() {
    Json data = Json::object();
    for (const auto& st : setting_rows()) data.set(st.id, Json(pref(st.id)));
    if (pref("exportkey") == "on" && !tmdb_key().empty())
        data.set("tmdbkey", Json(tmdb_key()));  // only when asked: it is a secret in a plain file
    Json doc = Json::object();
    doc.set("app", Json("ArmchairIPTV"));
    doc.set("version", Json(prefs::VERSION));
    doc.set("settings", data);
    std::string path = settings_file();
    std::ofstream f(path, std::ios::binary);
    if (!f) {
        emit toast(qs("Couldn't save the settings file: " + plat::native_path(path)));
        return;
    }
    f << doc.dump(false) << "\n";
    emit toast(qs("Settings saved to " + plat::native_path(path)));
}
void import_settings() {
    std::string path = settings_file();
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        emit toast(qs("No settings file: put ArmchairIPTV-settings.json in " +
                      plat::native_path(std::filesystem::path(path).parent_path().string())));
        return;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    auto doc = Json::parse(ss.str());
    if (!doc || !doc->is_object() || !doc->get("settings").is_object()) {
        emit toast("That is not a settings file ArmchairIPTV can read");
        return;
    }
    const Json data = doc->get("settings");
    std::map<std::string, prefs::Setting> rows;
    for (const auto& st : setting_rows())
        if (data.find(st.id)) rows[st.id] = st;
    if (data.get("tmdbkey").truthy())
        for (const auto& st : prefs::SETTINGS)
            if (st.id == "tmdbkey") rows["tmdbkey"] = st;
    std::vector<std::string> order;
    for (const auto& kv : rows) order.push_back(kv.first);
    auto late = [](const std::string& i) { return i == "theme" || i == "usecustom"; };
    std::stable_sort(order.begin(), order.end(),
                     [&](const std::string& a, const std::string& b) {  // the custom colours first, the theme and its switch last
                         return std::make_pair(late(a), !in(prefs::CUSTOM_ROWS, a)) <
                                std::make_pair(late(b), !in(prefs::CUSTOM_ROWS, b));
                     });
    int done = 0;
    for (const auto& sid : order) {
        const prefs::Setting& st = rows[sid];
        std::string val = py_str(data.get(sid));
        if (in(prefs::CUSTOM_ROWS, sid)) {
            std::string h = prefs::clean_hex(val);
            if (h.empty() && val == "auto") h = "auto";
            if (h.empty()) continue;
            store_.set("armchair/pref_" + sid, h);
            pref_cache_.clear();
        } else if (st.kind == "text")
            store_pref(sid, val);
        else if (prefs::find_in(st.choices, val) != nullptr || (st.kind == "toggle" && (val == "on" || val == "off"))) {
            if (pref(sid) != val) store_pref(sid, val);
        } else
            continue;
        done++;
    }
    bump();
    emit themeChanged();
    emit toast(qs("Imported " + std::to_string(done) + " settings"));
}
