// Updates (internals, included inside Backend): look at GitHub's releases, offer a newer one, and on Yes download it, check it
// against the release's SHA256SUMS and install it. An AppImage replaces itself and starts again; a Windows installer install runs
// the setup program quietly; anything else (a build from source, the zip) is only told where the release is.
// The window shows the state through the update* properties (see UpdateDialog.qml); Settings has the on/off switch and "Check now".

// Where the running program can update itself: "appimage", "windows" or "" (it cannot: say where the release is).
std::string update_how() const {
#ifdef _WIN32
    std::filesystem::path exe = ss(QCoreApplication::applicationFilePath());
    std::error_code ec;
    return std::filesystem::exists(exe.parent_path() / "unins000.exe", ec) ? "windows" : "";  // put there by the installer
#else
    const char* image = std::getenv("APPIMAGE");
    if (!image || !*image) return "";
    std::error_code ec;
    std::filesystem::path p = image;
    if (!std::filesystem::is_regular_file(p, ec)) return "";
    return access(p.parent_path().c_str(), W_OK) == 0 ? "appimage" : "";  // the folder must take a new file beside it
#endif
}
static const char* update_platform() {
#ifdef _WIN32
    return "windows";
#elif defined(__aarch64__)
    return "linux-aarch64";
#else
    return "linux-x86_64";
#endif
}
std::string update_status() const {
    if (!upd_note_.empty()) return upd_note_;
    if (upd_state_ == "offer") return "Version " + upd_offer_.version + " is available. Enter to see it";
    return "Version " + prefs::VERSION + ". Enter looks for a newer one";
}
bool updateShown() const {
    return !upd_state_.empty();
}
QString updateTitle() const {
    if (upd_state_ == "offer") return qs("ArmchairIPTV " + upd_offer_.version + " is available");
    if (upd_state_ == "working") return qs("Updating to " + upd_offer_.version);
    if (upd_state_ == "failed") return qs("The update did not work");
    return QString();
}
QString updateText() const {
    return qs(upd_text_);
}
double updateFraction() const {
    return upd_frac_;
}
QVariantList updateRows() const {
    QVariantList rows;
    auto add = [&](const char* id, const char* label) {
        QVariantMap m;
        m["id"] = id;
        m["label"] = label;
        rows.append(m);
    };
    if (upd_state_ == "offer") {
        if (!upd_how_.empty() && upd_offer_.can_install()) add("install", "Update now");
        else add("page", "Open the release page");
        add("later", "Not now");
        add("skip", "Skip this version");
    } else if (upd_state_ == "failed") {
        add("page", "Open the release page");
        add("later", "Close");
    } else if (upd_state_ == "working" && upd_frac_ >= 0 && !upd_installing_) {
        add("cancel", "Cancel");
    }
    return rows;
}
// What the release's notes say, in plain lines for the dialog: no headings marks, no bullets, at most a short run of text.
static std::string update_plain_notes(const std::string& md) {
    std::string out;
    size_t pos = 0;
    int lines = 0;
    while (pos < md.size() && lines < 8 && out.size() < 600) {
        size_t end = md.find('\n', pos);
        std::string line = md.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
        pos = end == std::string::npos ? md.size() : end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        size_t a = 0;
        while (a < line.size() && (line[a] == '#' || line[a] == ' ' || line[a] == '*' || line[a] == '-')) a++;
        line = line.substr(a);
        std::string clean;
        for (char c : line)
            if (c != '*' && c != '`') clean += c;
        if (clean.empty()) continue;
        if (clean.size() > 110) clean = clean.substr(0, 107) + "...";
        out += (out.empty() ? "" : "\n") + clean;
        lines++;
    }
    return out;
}
void update_set(const std::string& state, const std::string& text = "", double frac = -1) {
    upd_state_ = state;
    upd_text_ = text;
    upd_frac_ = frac;
    emit updateChanged();
}
// Looks at GitHub. Without `manual` it keeps to the setting and to once a day, and says nothing when there is nothing new.
void update_check(bool manual) {
    if (upd_busy_ || upd_state_ == "working") return;
    if (!manual) {
        if (pref("updates") != "on" || args_.demo) return;
        long long last = 0;
        try {
            last = std::stoll(ss_get("armchair/update_last", "0"));
        } catch (...) {
        }
        if (static_cast<long long>(std::time(nullptr)) - last < 86400 && last <= static_cast<long long>(std::time(nullptr))) return;
    }
    upd_busy_ = true;
    if (manual) {
        upd_note_ = "Looking for a newer version...";
        bump();
    }
    workers_.run([this, manual] {
        std::string err;
        std::optional<update::Offer> offer;
        try {
            QtHttp http;
            HttpRequest rq;
            rq.url = update::RELEASES_URL;
            rq.headers = {{"User-Agent", "ArmchairIPTV"}, {"Accept", "application/vnd.github+json"}};
            rq.connect_timeout = 10;
            rq.read_timeout = 15;
            rq.max_bytes = 4 << 20;
            HttpResponse resp = http.send(rq);
            if (resp.status != 200) {
                err = resp.status == 403 || resp.status == 429 ? "GitHub says too many requests, try again later"
                                                               : "GitHub answered " + std::to_string(resp.status);
            } else {
                auto list = update::parse_releases(resp.body);
                if (list.empty()) err = "GitHub sent something that is not a release list";
                else offer = update::pick(list, prefs::VERSION, update_platform(), true);
            }
        } catch (const std::exception& e) {
            err = std::string("Can't reach GitHub: ") + e.what();
        }
        post([this, manual, err, offer] {
            upd_busy_ = false;
            if (err.empty()) store_.set("armchair/update_last", std::to_string(static_cast<long long>(std::time(nullptr))));
            else log_line("Update check: " + err);
            store_.sync();
            upd_note_.clear();
            if (!err.empty()) {
                if (manual) upd_note_ = err;
                bump();
                return;
            }
            if (!offer) {
                if (manual) upd_note_ = "You have the newest version (" + prefs::VERSION + ")";
                bump();
                return;
            }
            const bool skipped = ss_get("armchair/update_skip", "") == offer->version;
            if (skipped && !manual) {
                bump();
                return;
            }
            upd_offer_ = *offer;
            upd_how_ = update_how();
            if (!manual && playing_) {  // never over a programme: say so and leave it for Settings
                emit toast(qs("Version " + offer->version + " is out. Settings, System, Check for updates"));
                bump();
                return;
            }
            std::string notes = update_plain_notes(offer->release.notes);
            std::string how = !upd_how_.empty() && offer->can_install()
                                  ? "Yes installs it and starts the app again."
                                  : offer->can_install() ? "This copy cannot update itself, so Yes opens the release page."
                                                         : "This release has no file this app can install by itself, so Yes opens the release page.";
            update_set("offer", (notes.empty() ? "" : notes + "\n\n") + how);
            log_line("Update: " + offer->version + " is available (running " + prefs::VERSION + ")");
            bump();
        });
    });
}
void update_action(const std::string& id) {
    if (id == "cancel") {
        upd_cancel_ = true;
        return;
    }
    if (id == "later") {
        if (upd_state_ != "working") update_set("");
        return;
    }
    if (id == "skip") {
        store_.set("armchair/update_skip", upd_offer_.version);
        store_.sync();
        update_set("");
        return;
    }
    if (id == "page") {
        QDesktopServices::openUrl(QUrl(qs(upd_offer_.release.page.empty() ? "https://github.com/Lds502/ArmchairIPTV/releases"
                                                                        : upd_offer_.release.page)));
        update_set("");
        return;
    }
    if (id == "install") update_install();
}
void update_fail(const std::string& why) {
    log_line("Update failed: " + why);
    update_set("failed", why);
}
void update_install() {
    if (upd_state_ != "offer" || !upd_offer_.can_install() || upd_how_.empty()) return;
    if (!rec_.empty()) {
        update_fail("A recording is running. Stop it first, then update");
        return;
    }
    const update::Offer offer = upd_offer_;
    const std::string how = upd_how_;
    std::string dest;
    if (how == "appimage") dest = std::string(std::getenv("APPIMAGE")) + ".new";
    else dest = app_dir() + "/update/" + offer.file.name;
    // only GitHub's own addresses are trusted for the program
    auto from_github = [](const std::string& u) {
        QUrl q(qs(u));
        QString h = q.host().toLower();
        return q.scheme() == "https" && (h == "github.com" || h.endsWith(".github.com") || h.endsWith(".githubusercontent.com"));
    };
    if (!from_github(offer.file.url) || !from_github(offer.sums.url)) {
        update_fail("The release points somewhere other than GitHub, so it was not downloaded");
        return;
    }
    upd_cancel_ = false;
    upd_installing_ = false;
    update_set("working", "Getting the checksums...", 0);
    workers_.run([this, offer, how, dest] {
        std::string err;
        bool cancelled = false;
        try {
            std::filesystem::create_directories(std::filesystem::path(dest).parent_path());
            std::error_code ec;
            std::filesystem::remove(dest, ec);
            QtHttp http;
            HttpRequest sq;
            sq.url = offer.sums.url;
            sq.headers = {{"User-Agent", "ArmchairIPTV"}};
            sq.connect_timeout = 10;
            sq.read_timeout = 20;
            sq.max_bytes = 1 << 20;
            HttpResponse sr = http.send(sq);
            if (sr.status != 200) throw std::runtime_error("the checksum list answered " + std::to_string(sr.status));
            const std::string want = update::checksum_for(sr.body, offer.file.name);
            if (want.empty()) throw std::runtime_error("the checksum list does not mention " + offer.file.name);
            post([this] { update_set("working", "Downloading...", 0); });
            std::ofstream out(dest, std::ios::binary);
            if (!out) throw std::runtime_error("cannot write " + dest);
            update::Sha256 hash;
            long long got = 0;
            HttpRequest fq;
            fq.url = offer.file.url;
            fq.headers = {{"User-Agent", "ArmchairIPTV"}};
            fq.connect_timeout = 15;
            fq.read_timeout = 60;
            fq.on_chunk = [&](const char* p, size_t n) {
                if (upd_cancel_) {
                    cancelled = true;
                    return false;
                }
                out.write(p, static_cast<std::streamsize>(n));
                hash.add(p, n);
                got += static_cast<long long>(n);
                return static_cast<bool>(out);
            };
            auto last = std::make_shared<int>(-1);
            fq.on_data = [this, last, &offer](long long g, long long total) {
                long long all = total > 0 ? total : offer.file.size;
                int shown = all > 0 ? static_cast<int>(g * 100 / all) : static_cast<int>(g >> 20);
                if (shown == *last) return;
                *last = shown;
                double frac = all > 0 ? std::min(1.0, static_cast<double>(g) / static_cast<double>(all)) : 0.0;
                std::string t = all > 0 ? "Downloading... " + std::to_string(shown) + "%" : "Downloading... " + std::to_string(shown) + " MB";
                post([this, t, frac] {
                    if (upd_state_ == "working") update_set("working", t, frac);
                });
            };
            HttpResponse fr;
            try {
                fr = http.send(fq);
            } catch (const std::exception&) {
                if (!cancelled) throw;
            }
            out.close();
            if (cancelled) {
                std::filesystem::remove(dest, ec);
            } else {
                if (fr.status != 200) throw std::runtime_error("the download answered " + std::to_string(fr.status));
                if (offer.file.size > 0 && got != offer.file.size) throw std::runtime_error("the download is incomplete");
                if (hash.hex() != want) {
                    std::filesystem::remove(dest, ec);
                    throw std::runtime_error("the download does not match its checksum, so it was not installed");
                }
            }
        } catch (const std::exception& e) {
            err = e.what();
            std::error_code ec;
            std::filesystem::remove(dest, ec);
        }
        post([this, err, cancelled, how, dest, offer] {
            if (cancelled) {
                update_set("");
                return;
            }
            if (!err.empty()) {
                update_fail(err);
                return;
            }
            update_apply(how, dest, offer.version);
        });
    });
}
// The file is here and checked: put it in place and start the new version.
void update_apply(const std::string& how, const std::string& file, const std::string& version) {
    upd_installing_ = true;
    update_set("working", "Installing " + version + "...", 1);
    log_line("Update: installing " + version + " (" + how + ")");
    if (!rec_.empty()) stop_recording("Recording stopped");
    QStringList args = QCoreApplication::arguments();
    if (!args.isEmpty()) args.removeFirst();
#ifdef _WIN32
    (void)args;
    if (!QProcess::startDetached(qs(file), {"/SILENT", "/CLOSEAPPLICATIONS", "/RESTARTAPP=1"})) {
        upd_installing_ = false;
        update_fail("The installer would not start");
        return;
    }
    QTimer::singleShot(500, [] { QCoreApplication::quit(); });
#else
    std::error_code ec;
    const std::string image = std::getenv("APPIMAGE") ? std::getenv("APPIMAGE") : "";
    std::filesystem::permissions(file, std::filesystem::perms::owner_all | std::filesystem::perms::group_read |
                                           std::filesystem::perms::group_exec | std::filesystem::perms::others_read |
                                           std::filesystem::perms::others_exec,
                                 ec);
    if (ec) {
        upd_installing_ = false;
        update_fail("Cannot make the new file runnable: " + ec.message());
        return;
    }
    std::filesystem::rename(file, image, ec);  // replaces the running file in one step; the running copy keeps working
    if (ec) {
        upd_installing_ = false;
        update_fail("Cannot replace the old file: " + ec.message());
        return;
    }
    // start it again once this one has gone (the shell waits, so the two never run together)
    QStringList sh = {"-c", "sleep 2; exec \"$0\" \"$@\"", qs(image)};
    sh += args;
    QProcess::startDetached("/bin/sh", sh);
    QTimer::singleShot(300, [] { QCoreApplication::quit(); });
#endif
}
update::Offer upd_offer_;
std::string upd_state_, upd_text_, upd_note_, upd_how_;
double upd_frac_ = -1;
std::atomic<bool> upd_busy_{false}, upd_cancel_{false};
bool upd_installing_ = false;
