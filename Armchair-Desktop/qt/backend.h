// The object the QML talks to (armchair.py's class Backend). STAGE 1: start-up, categories, channel loading, the guide fetchers,
// settings access. Still to come in later stages: playback (playIndex, zap, pause, seek, catch-up), settings screens
// (settingRows, stepSetting ...), films and shows, search, favourites screens, playlist screens, recording, library, theme/layout
// properties. NOT COMPILED OR TESTED YET: it needs Qt 6 and is built with the application (AUTOMOC).
#pragma once
#include <QDesktopServices>
#include <QDir>
#include <QFontDatabase>
#include <QCoreApplication>
#include <QObject>
#include <QProcessEnvironment>
#include <QThread>
#include <QProcess>
#include <QStorageInfo>
#include <QStringList>
#include <QSettings>
#include <QTimer>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <memory>
#include <deque>
#include <mutex>
#include <regex>
#ifndef _WIN32
#include <unistd.h>
#endif
#include <thread>
#include "../core/afr.h"
#include "../core/appicon.h"
#include "../core/applog.h"
#include "../core/gpumon.h"
#include "../core/trailer.h"
#include "../core/update.h"
#include "app_icon.h"
#include "keep_awake.h"
#include "mpv_video.h"
#include "../core/library.h"
#include "../core/open_source.h"
#include "../core/prefs.h"
#include "../core/privacy.h"
#include "../core/recommend.h"
#include "../core/imdb.h"
#include "../core/tmdb.h"
#include "../core/guide_fetch.h"
#include "workers.h"
#include "../core/logos.h"
#include "models.h"
#include "player.h"
#include "qjson.h"
#include "qt_http.h"
#include "qt_settings.h"

namespace arm {

inline const char* CONT_ID = "__continue__";
inline const char* REC_ID = "__recommended__";
inline const char* SEARCH_ID = "__search__";
struct lib_ext {
    std::string name;
    std::vector<std::string> cmd;
};

struct Args {
    bool demo = false, embedded = true;
    std::string server, user, password, playlist, user_agent;
};

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList categories READ categories NOTIFY rowsChanged)
    Q_PROPERTY(int initialCategory READ initialCategory NOTIFY categoriesChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY statusChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QString section READ section NOTIFY sectionChanged)
    Q_PROPERTY(QString groupBy READ groupBy NOTIFY groupByChanged)
    Q_PROPERTY(QString groupOrder READ groupOrder NOTIFY groupByChanged)
    Q_PROPERTY(bool groupScreen READ groupScreen NOTIFY settingsChanged)
    Q_PROPERTY(bool recentRow READ recentRow NOTIFY settingsChanged)
    Q_PROPERTY(QVariantList groupLogos READ groupLogos NOTIFY logosChanged)
    Q_PROPERTY(bool importing READ importing NOTIFY importChanged)
    Q_PROPERTY(QString importText READ importText NOTIFY importChanged)
    Q_PROPERTY(double importFraction READ importFraction NOTIFY importChanged)
    Q_PROPERTY(bool updateShown READ updateShown NOTIFY updateChanged)
    Q_PROPERTY(QString updateTitle READ updateTitle NOTIFY updateChanged)
    Q_PROPERTY(QString updateText READ updateText NOTIFY updateChanged)
    Q_PROPERTY(double updateFraction READ updateFraction NOTIFY updateChanged)
    Q_PROPERTY(QVariantList updateRows READ updateRows NOTIFY updateChanged)
    Q_PROPERTY(bool lightMode READ lightMode NOTIFY settingsChanged)
    Q_PROPERTY(bool embedded READ embedded CONSTANT)
    Q_PROPERTY(bool playing READ playing NOTIFY playerChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY playerChanged)
    Q_PROPERTY(bool buffering READ buffering NOTIFY playerChanged)
    Q_PROPERTY(double position READ position NOTIFY tickChanged)
    Q_PROPERTY(double scrubPos READ position NOTIFY scrubMoved)
    Q_PROPERTY(double duration READ duration NOTIFY tickChanged)
    Q_PROPERTY(QVariantList badges READ badges NOTIFY playerChanged)
    Q_PROPERTY(QString typed READ typed NOTIFY playerChanged)
    Q_PROPERTY(QVariantMap current READ current NOTIFY playerChanged)
    Q_PROPERTY(bool waitingFrame READ waitingFrame NOTIFY frameChanged)
    Q_PROPERTY(int hudSeconds READ hudSeconds NOTIFY settingsChanged)
    Q_PROPERTY(QString theme READ theme NOTIFY themeChanged)
    Q_PROPERTY(QString layout READ layout NOTIFY layoutChanged)
    Q_PROPERTY(bool layoutCustom READ layoutCustom NOTIFY layoutChanged)
    Q_PROPERTY(QString previewSize READ previewSize NOTIFY layoutChanged)
    Q_PROPERTY(QString previewSide READ previewSide NOTIFY layoutChanged)
    Q_PROPERTY(QString menuSize READ menuSize NOTIFY layoutChanged)
    Q_PROPERTY(QString decoder READ decoder NOTIFY decoderChanged)
    Q_PROPERTY(QString epgShift READ epgShift NOTIFY epgShiftChanged)
    Q_PROPERTY(QString accent READ accent NOTIFY accentChanged)
    Q_PROPERTY(QString themeShade READ themeShade NOTIFY settingsChanged)
    Q_PROPERTY(QString appIconPick READ appIconPick NOTIFY settingsChanged)
    Q_PROPERTY(QString customBg READ customBg NOTIFY settingsChanged)
    Q_PROPERTY(QString customText READ customText NOTIFY settingsChanged)
    Q_PROPERTY(QString customSurface READ customSurface NOTIFY settingsChanged)
    Q_PROPERTY(QString customAccent READ customAccent NOTIFY settingsChanged)
    Q_PROPERTY(int skipBar READ skipBar NOTIFY settingsChanged)
    Q_PROPERTY(int skipButton READ skipButton NOTIFY settingsChanged)
    Q_PROPERTY(QString backExit READ backExit NOTIFY settingsChanged)
    Q_PROPERTY(QString backPlay READ backPlay NOTIFY settingsChanged)
    Q_PROPERTY(double cornerScale READ cornerScale NOTIFY settingsChanged)
    Q_PROPERTY(int uiTransparency READ uiTransparency NOTIFY settingsChanged)
    Q_PROPERTY(int searchDelay READ searchDelay NOTIFY settingsChanged)
    Q_PROPERTY(bool motionOn READ motionOn NOTIFY settingsChanged)
    Q_PROPERTY(bool clock12 READ clock12 NOTIFY settingsChanged)
    Q_PROPERTY(QString fontFamily READ fontFamily NOTIFY settingsChanged)
    Q_PROPERTY(QString posterSize READ posterSize NOTIFY settingsChanged)
    Q_PROPERTY(QString vodView READ vodView NOTIFY settingsChanged)
    Q_PROPERTY(QString vodInfo READ vodInfo NOTIFY settingsChanged)
    Q_PROPERTY(QString listRows READ listRows NOTIFY settingsChanged)
    Q_PROPERTY(QString listText READ listText NOTIFY settingsChanged)
    Q_PROPERTY(QString listWidth READ listWidth NOTIFY settingsChanged)
    Q_PROPERTY(int settingsRev READ settingsRev NOTIFY settingsChanged)
    Q_PROPERTY(QVariantList settingSections READ settingSections CONSTANT)
    Q_PROPERTY(QVariantList settingSubsections READ settingSubsections CONSTANT)
    Q_PROPERTY(double videoScale READ videoScale NOTIFY videoScaleChanged)
    Q_PROPERTY(bool guideHold READ guideHold NOTIFY guideHoldChanged)
    Q_PROPERTY(QVariantList playlists READ playlists NOTIFY playlistsChanged)
    Q_PROPERTY(QVariantList sourceKinds READ sourceKinds CONSTANT)
    Q_PROPERTY(QVariantList refreshChoices READ refreshChoices CONSTANT)
    Q_PROPERTY(QVariantMap overlay READ overlay NOTIFY tickChanged)
    Q_PROPERTY(QVariantMap catchupView READ catchupView NOTIFY tickChanged)
    Q_PROPERTY(double behind READ behind NOTIFY tickChanged)
    Q_PROPERTY(double rewindPending READ rewindPending NOTIFY tickChanged)
    Q_PROPERTY(bool screenSwitching READ screenSwitching NOTIFY playerChanged)
    Q_PROPERTY(bool vodPlaying READ vodPlaying NOTIFY playerChanged)
    Q_PROPERTY(bool recording READ recording NOTIFY playerChanged)
    Q_PROPERTY(QVariantList searchRows READ searchRows NOTIFY searchChanged)
    Q_PROPERTY(QString vodSortName READ vodSortName NOTIFY vodSortChanged)
    Q_PROPERTY(QVariantList vodSortLabels READ vodSortLabels CONSTANT)
    Q_PROPERTY(int vodSortIndex READ vodSortIndex NOTIFY vodSortChanged)
    Q_PROPERTY(bool vodSortable READ vodSortable NOTIFY vodSortChanged)
    Q_PROPERTY(QVariantMap detail READ detail NOTIFY detailChanged)
    Q_PROPERTY(bool trailerOn READ trailerOn NOTIFY playerChanged)
    Q_PROPERTY(bool trailerBusy READ trailerBusy NOTIFY playerChanged)
    Q_PROPERTY(QString trailerError READ trailerError NOTIFY playerChanged)
public:
    ChannelModel model;
    ItemModel items;

    Backend(Args args, QSettings& settings, QObject* parent = nullptr)
        : QObject(parent), model(this), items(this), args_(std::move(args)), qs_(settings), store_(settings) {
        history_timer_.setSingleShot(true);
        connect(
            &model, &ChannelModel::wantEpg, this,
            [this](const QVariant& sid) {
                if (fetcher_) fetcher_->request(ss_of(sid));
            },
            Qt::QueuedConnection);
        connect(
            &model, &ChannelModel::wantWeek, this,
            [this](const QVariant& sid) {
                ask_week(from_variant(sid));
            },
            Qt::QueuedConnection);
        connect(this, &Backend::categoriesChanged, this, [this] { emit rowsChanged(); });
        connect(this, &Backend::notice, this, [this](const QString& t) { set_status(ss(t), true); });
        if (!qs_.value("armchair/savesearch_prev").toString().isEmpty()) {  // closed during private viewing: back to what it was
            qs_.setValue("armchair/pref_savesearch", qs_.value("armchair/savesearch_prev"));
            qs_.remove("armchair/savesearch_prev");
        }
        if (!qs_.value("armchair/recommend_prev").toString().isEmpty()) {
            qs_.setValue("armchair/pref_recommend", qs_.value("armchair/recommend_prev"));
            qs_.remove("armchair/recommend_prev");
        }
        http_factory_ = [] { return std::make_unique<QtHttp>(); };
        logo_dir_ = std::make_unique<logos::LogoFolder>();
        connect(this, &Backend::playerChanged, this,
                &Backend::tickChanged);  // a full change refreshes the clock-driven numbers too
        connect(this, &Backend::tickChanged, this, &Backend::scrubMoved);
        setup_player();
        setup_art();
        apply_prefs();
        init_system();
    }
    ~Backend() override {
        shutting_down_ = true;
        stop_system();
        NetThread::stop();  // no worker is left waiting for an answer
        search_worker_.stop();
        detail_workers_.stop();
        open_workers_.stop();
        workers_.stop();
        if (player_) player_->shutdown();
        meta_f_.reset();
        fetcher_.reset();
        week_fetcher_.reset();
        art_.reset();
        source_.reset();
        QCoreApplication::removePostedEvents(this);  // an answer still queued can hold a playlist, which uses store_
    }

#include "backend/properties.inc"  // The properties the QML reads: settings-backed values, and the TV screens' own state

    // ---- slots the QML calls ----
    Q_INVOKABLE void start() {
        guarded("start", [this] {
            try {
                player_->warm_up();
            } catch (...) {
            }  // on this thread, in both modes: a second thread starting mpv while the first Enter asks for it crashed the window
               // mode
            begin_load();
            QTimer::singleShot(8000, this, [this] { update_check(false); });  // later, so it never slows the start
        });
    }
    Q_INVOKABLE void updateAction(const QString& id) {
        guarded("updateAction", [this, id] { update_action(ss(id)); });
    }
    Q_INVOKABLE void rememberGroup(const QString& code) {
        store_.set("armchair/lastgroup_" + section_ + "_" + ss(groupBy()), ss(code));
        store_.sync();
    }
    Q_INVOKABLE int toggleGroup(int row) {
        auto r = rows();
        if (row < 0 || row >= static_cast<int>(r.size()) || !r[row].get("header").truthy()) return row;
        std::string code = r[row].get("code").str();
        bool opening = !r[row].get("open").truthy();
        open_[section_] = opening ? code : "";
        store_.set("armchair/lastgroup_" + section_ + "_" + ss(groupBy()), opening ? code : "");
        emit rowsChanged();
        auto n = rows();
        for (size_t i = 0; i < n.size(); i++)
            if (n[i].get("code").str() == code && n[i].get(opening ? "indent" : "header").truthy()) return static_cast<int>(i);
        return row;
    }
    Q_INVOKABLE int groupOf(int row) {
        auto r = rows();
        if (row < 0 || row >= static_cast<int>(r.size())) return row;
        if (!r[row].get("indent").truthy()) return row;
        for (int i = row; i >= 0; i--)
            if (r[i].get("header").truthy()) return i;
        return row;
    }
    Q_INVOKABLE QVariantMap groupInfo(const QString& code) {
        auto kids = group_contents(ss(code));
        long long total = 0;
        for (const auto& k : kids) total += static_cast<long long>(k.get("count").number());
        size_t n = kids.size();
        std::string text = std::to_string(n) + (n == 1 ? " category" : " categories");
        if (total) text += " and " + prefs::with_commas(total) + " channels";
        QVariantMap m;
        m.insert("text", qs(text));
        return m;
    }
    Q_INVOKABLE QVariantList groupContents(const QString& code) { return to_list(group_contents(ss(code))); }
    Q_INVOKABLE void requestLogos(const QString& category_id) {
        const auto cat = catalog();
        std::string id = ss(category_id);
        if (!cat || id == logos_for_) return;
        logos_for_ = id;
        logos_.clear();
        emit logosChanged();
        workers_.run([this, cat, id] {
            std::vector<std::string> icons;
            try {
                icons = cat->category_logos(id);
            } catch (const std::exception& e) {
                log_line(std::string("logos failed: ") + e.what());
            }
            post([this, id, icons] {
                if (id != logos_for_) return;
                logos_.clear();
                for (const auto& u : icons) logos_.push_back(qs(u));
                emit logosChanged();
            });
        });
    }
    Q_INVOKABLE void skipImport() {
        imp_skip_ = true;
        emit importChanged();
    }
    Q_INVOKABLE void loadChannels(const QString& category_id) {
        guarded("loadChannels", [&] {
            const auto cat = catalog();
            if (!cat) return;
            cat_ = ss(category_id);
            seq_++;
            if (is_fav_id(Json(cat_)) || cat_ == RECENT_ID) {
                set_rows(cat->channels(Json(cat_)));
                return;
            }  // local: no thread needed
            set_status("Loading channels...");
            std::string id = cat_;
            work("chans", seq_, [cat, id](Payload& p) { p.rows = cat->channels(Json(id)); });
        });
    }
    Q_INVOKABLE void playIndex(int index) {
        guarded("playIndex", [&] {
            const Json* ch = model.rows().row(index);
            if (ch) {
                Json c = *ch;
                play(c, rows_of_model(), index, cat_);
            }
        });
    }
    Q_INVOKABLE void zap(int delta) {
        guarded("zap", [&] { zap_by(delta); });
    }
    Q_INVOKABLE void digit(const QString& d) {
        guarded("digit", [&] { on_digit(ss(d)); });
    }
    Q_INVOKABLE void togglePause() {
        guarded("togglePause", [&] {
            log_line("pause asked for (key, button or click)");
            player_->toggle_pause();
        });
    }
    Q_INVOKABLE void playLast() {
        guarded("playLast", [&] {
            std::optional<Json> ch;
            if (prev_)
                ch = *prev_;
            else if (catalog()) {
                Json l = catalog()->last_played();
                if (l.truthy() && !(cur_ && py_eq(l.get("id"), cur_->get("id")))) ch = l;
            }
            if (!ch) {
                player_->osd("No previous channel", 2000);
                return;
            }
            int i = -1;
            for (size_t n = 0; n < zap_rows_.size(); n++)
                if (py_eq(zap_rows_[n].get("id"), ch->get("id"))) {
                    i = static_cast<int>(n);
                    break;
                }
            play(*ch, zap_rows_, i, zap_cat_);
        });
    }
    Q_INVOKABLE void stopPlayback() {
        guarded("stopPlayback", [&] {
            remember_resume(true);
            reload_rec_if_shown();  // what was just watched changes the suggestions
            screen_back();
            player_->stop();
            playing_ = false;
            history_timer_.stop();
            stall_timer_.stop();
            emit playerChanged();
        });
    }
    // ---- settings slots ----
    Q_INVOKABLE void setTheme(const QString& name) {
        store_.set("armchair/theme", ss(name));
        store_.sync();
        emit themeChanged();
    }
    Q_INVOKABLE void setLayout(const QString& name) {
        if (!in(LAYOUTS, ss(name))) return;
        store_.set("armchair/layout", ss(name));
        store_.sync();
        emit layoutChanged();
    }
    Q_INVOKABLE void setPreviewSize(const QString& n) { set_choice("armchair/previewsize", PREVIEW_SIZES, ss(n)); }
    Q_INVOKABLE void setPreviewSide(const QString& n) { set_choice("armchair/previewside", PREVIEW_SIDES, ss(n)); }
    Q_INVOKABLE void setMenuSize(const QString& n) { set_choice("armchair/menusize", MENU_SIZES, ss(n)); }
    Q_INVOKABLE void setGroupBy(const QString& n) {
        set_choice("armchair/groupby", GROUP_BY, ss(n));
        emit groupByChanged();
        emit categoriesChanged();
    }
    Q_INVOKABLE void setGroupOrder(const QString& n) {
        std::string v = ss(n);
        store_pref("sortby", v == "az" ? "name" : v == "size" ? "size" : "playlist");
    }
    Q_INVOKABLE void setDecoder(const QString& name) {
        if (!in(DECODERS, ss(name))) return;
        store_.set("armchair/decoder", ss(name));
        store_.sync();
        player_->set_decoder(ss(name));
        emit decoderChanged();
        if (args_.embedded && playing_ && !last_url_.empty()) {
            emit toast("Decoder changed - restarting the channel");
            start_url(last_url_, last_title_, last_vod_);
        }
    }
    Q_INVOKABLE void setEpgShift(const QString& name) {
        if (!in(EPG_SHIFTS, ss(name))) return;
        store_.set("armchair/epgshift", ss(name));
        if (ss(name) == "auto" && catalog()) {
            store_.remove(auto_key());
            catalog()->detect_again();
        }
        store_.sync();
        apply_epg_shift();
        emit epgShiftChanged();
        model.clearEpg();  // every row asks again, shifted
    }
    Q_INVOKABLE void setColour(const QString& sid, const QString& text) {
        std::string id = ss(sid), t = ss(text), hx = prefs::clean_hex(t);
        if (!in(prefs::CUSTOM_ROWS, id)) return;
        std::string low = t;
        for (auto& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (id == "csurface" && py_strip(low) == "auto") hx = "auto";
        if (hx.empty()) {
            emit toast("That is not a colour: use six hex digits, such as #1a2b3c");
            return;
        }
        store_pref(id, hx);
    }
    Q_INVOKABLE void
    setIconColor(const QString& want_q) {  // window and taskbar icon: a colour name, or the theme's accent as #rrggbb
        guarded("setIconColor", [&] {
            std::string want = ss(want_q);
            std::string name = appicon::colour_of(want) ? want : appicon::nearest(want);
            if (name == icon_name_) return;
            icon_name_ = name;
            QIcon icon = make_app_icon(name);
            QGuiApplication::setWindowIcon(icon);
            refresh_installed_icon(icon);
        });
    }
    Q_INVOKABLE void releaseGuideHold() { set_guide_hold(false); }
    Q_INVOKABLE void mark() {
        log_line(">>> MARK: something looked wrong just now");
        emit toast("Marked in the log");
    }
    Q_INVOKABLE void addSearch(const QString& query) {
        std::string q;
        {
            std::istringstream is(ss(query));
            std::string w, o;
            while (is >> w) o += (o.empty() ? "" : " ") + w;
            q = o;
        }
        if (cp_len(q) < 2 || !keeps_searches()) return;
        std::vector<std::string> rest, all = saved_searches();
        for (auto& x : all)
            if (py_lower(x) != py_lower(q)) rest.push_back(x);
        rest.insert(rest.begin(), q);
        if (rest.size() > 12) rest.resize(12);
        std::string joined;
        for (size_t i = 0; i < rest.size(); i++) joined += (i ? "\x1f" : "") + rest[i];
        store_.set("armchair/searches", joined);
        store_.sync();
        emit searchChanged();
    }
    Q_INVOKABLE void clearSearches() {
        store_.set("armchair/searches", "");
        store_.sync();
        emit searchChanged();
    }
    Q_INVOKABLE QStringList textHint(const QString& sid) {
        auto h = prefs::text_hint(ss(sid));
        return {qs(h.first), qs(h.second)};
    }

    Q_INVOKABLE QVariantList settingRows(const QString& section_q) {
        std::string section = ss(section_q);
        auto row = [](const std::string& id, const std::string& label, const std::string& help, const std::string& kind,
                      const std::string& value, bool on, bool colour, const std::string& hex) {
            QVariantMap m;
            m["id"] = qs(id);
            m["label"] = qs(label);
            m["help"] = qs(help);
            m["kind"] = qs(kind);
            m["value"] = qs(value);
            m["on"] = on;
            m["colour"] = colour;
            m["hex"] = qs(hex);
            return m;
        };
        QVariantList out;
        for (const auto& pill : prefs::PILLS)
            if (pill.first == section) {
                for (const auto& id : pill.second) {
                    const prefs::Page* pg = prefs::page_info(id);
                    out << row(id, pg ? pg->label : id, pg ? pg->help : "", "page", "", false, false, "");
                }
                return out;
            }
        std::string last;
        for (const auto& st : prefs::rows_for(section)) {
            if (!row_shown(st.id)) continue;
            if (st.group != last) {
                last = st.group;
                if (!last.empty()) out << row("_h_" + last, last, "", "header", "", false, false, "");
            }
            if (st.id == "pinned") {
                std::string names = pinned_names();
                out << row("pinned", st.label, st.help, "action", names.empty() ? "None" : names, false, false, "");
                continue;
            }
            std::string val = st.id == "clearhist"                                                ? clear_range_
                              : (st.kind == "choice" || st.kind == "toggle" || st.kind == "text") ? pref(st.id)
                                                                                                  : "";
            if (st.kind == "fixed") {
                out << row(st.id, st.label, st.help, "fixed", st.def, false, false, "");
                continue;
            }
            bool custom = in(prefs::CUSTOM_ROWS, st.id);
            if (st.id == "afr" && afr_ && !afr_->available()) {
                out << row(st.id, st.label, "Not available here. " + afr_->reason, st.kind, "Not available", false, false, "");
                continue;
            }
            out << row(st.id, st.label, st.help, st.kind, pref_text(st, val), val == "on", custom,
                       custom ? prefs::clean_hex(val) : "");
        }
        return out;
    }
    Q_INVOKABLE void stepSetting(const QString& sid_q, int d) {
        guarded("stepSetting", [&] {
            std::string sid = ss(sid_q);
            const prefs::Setting* st = prefs::by_id(sid);
            if (!st) return;
            if (st->kind == "toggle")
                store_pref(sid, pref(sid) == "on" ? "off" : "on");
            else if (sid == "clearhist") {
                clear_range_ = prefs::step(own_choices_of(*st), clear_range_, d);
                guide_note_.erase("clearhist");
                bump();
            } else if (st->kind == "choice")
                store_pref(sid, prefs::step(own_choices_of(*st), pref(sid), d));
        });
    }
    // mounted drives (USB sticks, extra disks) a recording could go to
    static std::vector<std::string> mounts() {
        std::vector<std::string> out;
        auto kids = [&](const std::filesystem::path& dir, auto&& each) {
            std::error_code ec;
            std::filesystem::directory_iterator it(dir, ec), end;
            for (; !ec && it != end; it.increment(ec)) {
                std::error_code e2;
                if (it->is_directory(e2)) each(it->path());
            }
        };
        auto add = [&](const std::filesystem::path& d) {
            if (plat::can(d.string(), 'w')) out.push_back(d.string());
        };
#ifdef _WIN32
        for (const QStorageInfo& v :
             QStorageInfo::mountedVolumes())  // C:/, D:/ ... (a removable drive that is plugged in counts)
            if (v.isValid() && v.isReady() && !v.isReadOnly()) out.push_back(v.rootPath().toStdString());
        return out;
#endif
        kids("/run/media", [&](const std::filesystem::path& user) { kids(user, add); });
        kids("/media", [&](const std::filesystem::path& user) {
            add(user);
            kids(user, add);
        });
        kids("/mnt", add);
        // drives mounted anywhere else (an fstab entry such as /data or /srv/tv)
        static const std::set<std::string> disk_types{"ext4",  "ext3",    "ext2",  "btrfs", "xfs", "f2fs", "ntfs",
                                                      "ntfs3", "fuseblk", "exfat", "vfat",  "zfs", "jfs"};
        static const std::set<std::string> system_dirs{"/",    "/boot", "/boot/efi", "/home", "/var",
                                                       "/usr", "/nix",  "/opt",      "/tmp",  "/efi"};
        std::ifstream mt("/proc/self/mounts");
        std::string dev, dir, type;
        while (mt >> dev >> dir >> type) {
            mt.ignore(4096, '\n');
            for (size_t p; (p = dir.find("\\040")) != std::string::npos;) dir.replace(p, 4, " ");
            if (disk_types.count(type) && !system_dirs.count(dir) && dir.rfind("/var/", 0) != 0 && dir.rfind("/snap", 0) != 0 &&
                dir.rfind("/boot", 0) != 0)
                add(dir);
        }
        std::sort(out.begin(), out.end());
        out.erase(std::unique(out.begin(), out.end()), out.end());
        return out;
    }
    // The folder browser: "" lists the places to start from; a path lists what is in it. Each entry is {kind, label, path}.
    Q_INVOKABLE QString shownPath(const QString& p) const {
        return qs(plat::native_path(ss(p)));
    }  // a path as the person reads it (backslashes on Windows)
    Q_INVOKABLE QVariantList browseFolders(const QString& path_q) {
        QVariantList out;
        guarded("browseFolders", [&] {
            auto add = [&](const char* kind, const std::string& label, const std::string& path) {
                QVariantMap m;
                m["kind"] = kind;
                m["label"] = qs(label);
                m["path"] = qs(path);
                out << m;
            };
            std::string path = ss(path_q);
            std::error_code ec;
            auto fwd = [](std::string x) {
                for (auto& c : x)
                    if (c == '\\') c = '/';
                return x;
            };  // one kind of slash for the screens (Windows takes both)
            if (path.empty()) {
                std::string home = fwd(home_dir());
                add("place", "Home  (" + home + ")", home);
                std::string vids = prefs::path_join(home, "Videos");
                if (std::filesystem::is_directory(vids, ec)) add("place", "Videos  (" + prefs::tidy_path(vids, home) + ")", vids);
                for (const auto& m : mounts()) add("place", "Drive  " + m, m);
#ifndef _WIN32
                add("place", "Whole computer  (/)", "/");
#endif
                return;
            }
            path = fwd(path);
            while (path.size() > 1 && path.back() == '/' && !(path.size() == 3 && path[1] == ':'))
                path.pop_back();  // "C:/" keeps its slash
            add("use", "Save recordings here", path);
            add("new", "Save in a new folder called Recordings, here", prefs::path_join(path, "Recordings"));
            std::string up = std::filesystem::path(path).parent_path().string();
            bool top = path == "/" || (path.size() == 3 && path[1] == ':');
            add("up", "Up one level", top ? std::string() : fwd(up));
            std::vector<std::string> names;
            std::filesystem::directory_iterator it(path, ec), end;
            for (; !ec && it != end; it.increment(ec)) {
                std::error_code e2;
                std::string n = it->path().filename().string();
                if (n.empty() || n[0] == '.' || !it->is_directory(e2)) continue;
                if (!plat::can(it->path().string(), 'r')) continue;
                names.push_back(n);
            }
            auto low = [](std::string x) {
                for (auto& c : x) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                return x;
            };
            std::sort(names.begin(), names.end(), [&](const std::string& a, const std::string& b) { return low(a) < low(b); });
            for (const auto& n : names) add("dir", n, prefs::path_join(path, n));
        });
        return out;
    }
    Q_INVOKABLE void chooseRecFolder(const QString& path) {
        guarded("chooseRecFolder", [&] { choose_rec_folder(ss(path)); });
    }
    // A folder typed in Settings: made if needed, checked for writing, then used like a chosen one.
    void choose_rec_folder(std::string path) {
        if (path.empty()) {
            store_pref("recdir", "");
            emit toast("Recordings go back to the usual folder");
            return;
        }
        if (path[0] == '~') path = home_dir() + path.substr(1);
#ifdef _WIN32
        for (auto& c : path)
            if (c == '\\') c = '/';
        bool whole = (path.size() >= 3 && path[1] == ':' && path[2] == '/') || path.compare(0, 2, "//") == 0;
        if (!whole) {
            emit toast("Type the whole path, starting with a drive such as D:/");
            return;
        }
#else
        if (path[0] != '/') {
            emit toast("Type the whole path, starting with /");
            return;
        }
#endif
        std::error_code ec;
        std::filesystem::create_directories(path, ec);
        if (ec || !plat::can(path, 'w')) {
            emit toast(qs("Cannot save to " + plat::native_path(path) + (ec ? ": " + ec.message() : " (not writable)")));
            return;
        }
        store_pref("recdir", path);
        emit toast(qs("Recordings will go to " + shown_path(path)));
    }
    // "412 GB free of 931 GB" for wherever recordings go (the nearest folder that exists, if the drive is unplugged)
    std::string rec_free_text() const {
        std::filesystem::path p = rec_dir();
        std::error_code ec;
        bool made = std::filesystem::exists(p, ec);
        while (!p.empty() && p != p.root_path() && !std::filesystem::exists(p, ec)) p = p.parent_path();
        std::filesystem::space_info sv{};
        if (p.empty()) return "Not known";
        sv = std::filesystem::space(p, ec);
        if (ec) return "Not known";
        auto gb = [](double b) {
            char buf[32];
            if (b >= 1e12)
                std::snprintf(buf, sizeof buf, "%.2f TB", b / 1e12);
            else
                std::snprintf(buf, sizeof buf, "%.1f GB", b / 1e9);
            return std::string(buf);
        };
        double free_b = static_cast<double>(sv.available), all_b = static_cast<double>(sv.capacity);
        std::string out = gb(free_b) + " free of " + gb(all_b);
        if (!made) out += " (folder is made on the first recording)";
        return out;
    }
    Q_INVOKABLE void setText(const QString& sid_q, const QString& value) {
        guarded("setText", [&] {
            std::string sid = ss(sid_q);
            const prefs::Setting* st = prefs::by_id(sid);
            if (!st || st->kind != "text") return;
            std::string v = ss(value), out;
            auto words = [&](const std::string& sep) {
                std::istringstream is(v);
                std::string w, o;
                while (is >> w) o += (o.empty() ? "" : sep) + w;
                return o;
            };
            if (sid == "recdir") {
                choose_rec_folder(py_strip(v));
                return;
            }
            if (sid == "vodprefixes" || sid == "cleannames" || sid == "epgextra")
                out = words(" ");
            else if (sid == "tmdbkey" || sid == "udpproxy")
                out = words("");
            else
                out = py_strip(v);
            store_pref(sid, out);
        });
    }
    Q_INVOKABLE void activateSetting(const QString& sid_q) {
        guarded("activateSetting", [&] {
            std::string sid = ss(sid_q);
            if (sid == "clearsearch") {
                clearSearches();
                emit toast("Previous searches cleared");
                bump();
            } else if (sid == "pinned") {
                clearPins();
                bump();
            } else if (sid == "refreshlist")
                refresh_playlist();
            else if (sid == "clearlogos")
                clear_pictures();
            else if (const prefs::Setting* st = prefs::by_id(sid); st && (st->kind == "choice" || st->kind == "toggle"))
                stepSetting(sid_q, 1);
            else if (sid == "refreshguide")
                refresh_guide(false);
            else if (sid == "clearepg")
                refresh_guide(true);
            else if (sid == "checkepg")
                check_guide_links();
            else if (sid == "clearhist")
                clear_history();
            else if (sid == "account")
                refresh_account();
            else if (sid == "library")
                run_library_check();
            else if (sid == "tmdbtest")
                run_tmdb_check();
            else if (sid == "imdbupdate")
                imdb_update();
            else if (sid == "updatecheck")
                update_check(true);
            else if (sid == "exportsettings")
                export_settings();
            else if (sid == "importsettings")
                import_settings();
            else if (sid == "resetall")
                reset_all_settings();
            else if (sid == "wipeall")
                wipe_everything();
            else if (st_is_action(sid))
                emit toast("That is not in this build yet");
        });
    }
    Q_INVOKABLE int togglePin(int row) {  // pin the country at `row` to the top, or unpin it; returns where it is afterwards
        int out = row;
        guarded("togglePin", [&] {
            std::vector<Json> r = rows();
            if (row < 0 || row >= static_cast<int>(r.size()) || !r[row].get("header").truthy()) return;
            std::string code = py_str(r[row].get("code"));
            std::vector<std::string> cur = pin_names(), keep;
            for (const auto& c : cur)
                if (c != code) keep.push_back(c);
            if (std::find(cur.begin(), cur.end(), code) == cur.end()) keep.push_back(code);
            std::string joined;
            for (size_t i = 0; i < keep.size(); i++) joined += (i ? "," : "") + keep[i];
            store_.set("armchair/pinned", joined);
            store_.sync();
            emit groupByChanged();
            emit rowsChanged();
            std::vector<Json> after = rows();
            for (size_t i = 0; i < after.size(); i++)
                if (after[i].get("header").truthy() && py_str(after[i].get("code")) == code) {
                    out = static_cast<int>(i);
                    return;
                }
        });
        return out;
    }
    Q_INVOKABLE void clearPins() {
        store_.set("armchair/pinned", "");
        store_.sync();
        emit groupByChanged();
        emit rowsChanged();
    }
    Q_INVOKABLE void resetSettings(const QString& scope_q) {
        guarded("resetSettings", [&] {
            std::string scope = ss(scope_q);
            bool every = scope.empty() || scope == "all";
            std::vector<std::string> pages, secs;
            if (every)
                for (const auto& p : prefs::SECTIONS) pages.push_back(p.id);
            else
                pages.push_back(scope);
            for (const auto& p : pages) {
                if (p == "appearance") {
                    secs.push_back("custom");
                    secs.push_back("vod");
                }  // the custom theme goes first
                for (const auto& pill : prefs::PILLS)
                    if (pill.first == p)
                        for (const auto& x : pill.second) secs.push_back(x);
                secs.push_back(p);
            }
            std::set<std::string> done;
            for (const auto& sec : secs) {
                if (!done.insert(sec).second) continue;
                for (const auto& st : prefs::rows_for(sec)) {
                    const std::string& sid = st.id;
                    if (st.kind == "text") {
                        if (sid != "tmdbkey") store_pref(sid, "");
                        continue;
                    }  // a reset never throws away the key
                    if ((st.kind != "choice" && st.kind != "toggle") || sid == "clearhist") continue;
                    if (in(prefs::CUSTOM_ROWS, sid)) {
                        store_.set("armchair/pref_" + sid, st.def);
                        pref_cache_.clear();
                    }  // no switching to the custom theme
                    else if (sid == "recdir" || pref(sid) != st.def)
                        store_pref(sid, st.def);
                }
            }
            if (std::find(pages.begin(), pages.end(), "appearance") != pages.end()) {
                for (const char* k : {"layout", "menusize", "previewsize", "previewside", "groupby", "grouporder"})
                    store_.remove(std::string("armchair/") + k);
                clearPins();
                emit categoriesChanged();
                emit layoutChanged();
            }
            store_.sync();
            apply_prefs();
            bump();
            emit toast(every ? "All settings are back to their defaults" : "This page is back to its defaults");
        });
    }

    // ---- the TV screens' slots ----
    // ---- films and shows ----
    Q_INVOKABLE void loadCategory(const QString& category_id) {
        guarded("loadCategory", [&] {
            std::string id = ss(category_id);
            if (id.rfind("group:", 0) == 0) return;  // a country row holds none
            if (section_ == "tv") {
                loadChannels(category_id);
                return;
            }
            const auto cat = catalog();
            if (!cat) return;
            seq_++;
            vod_cat_ = id;
            emit vodSortChanged();  // the sort bar shows only where sorting applies
            set_status("Loading...");
            std::string sec = section_;
            std::string real = id == ALL_ID ? "" : id;
            const std::vector<Json> favids = cat->vod_fav_ids(sec);  // the favourites belong to the window thread
            if (id == REC_ID) {
                if (!rec_active()) {
                    work("items", seq_, [favids](Payload& p) { p.favids = favids; });
                    return;
                }
                RecPlan plan = rec_plan(sec);  // read here; the ranking runs on a thread
                work("items", seq_, [this, cat, sec, plan, favids](Payload& p) {
                    p.rows = recommend_rows(*cat, sec, plan);
                    p.favids = favids;
                });
                return;
            }
            if (id == CONT_ID) {
                std::vector<Json> rows = continue_list(sec).items();
                work("items", seq_, [rows, favids](Payload& p) {
                    p.rows = rows;
                    p.favids = favids;
                });
                return;
            }
            if (id == FAV_ID) {
                work("items", seq_, [rows = cat->vod_fav_items(sec), favids](Payload& p) {
                    p.rows = rows;
                    p.favids = favids;
                });
                return;
            }
            work("items", seq_, [cat, sec, real, id, favids](Payload& p) {
                auto t0 = std::chrono::steady_clock::now();
                p.rows = cat->vod_items(sec, real);
                p.favids = favids;
                double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                if (took >= 1.0) {
                    char b[96];
                    std::snprintf(b, sizeof b, "%s list %s: %zu titles in %.1f s", sec.c_str(), id.c_str(), p.rows.size(), took);
                    log_line(b);
                }  // slow to arrive: the provider or the app?
            });
        });
    }
    Q_INVOKABLE void setSection(const QString& section_q) {
        guarded("setSection", [&] {
            std::string sec = ss(section_q);
            if (sec != "tv" && sec != "movies" && sec != "shows") return;
            const auto cat = catalog();
            if (!cat) return;
            if (sec == section_ && !cats_.empty()) return;
            section_ = sec;
            emit sectionChanged();
            seq_++;
            auto it = sec_cats_.find(sec);
            if (sec == "tv") {
                if (it != sec_cats_.end()) {
                    cats_ = it->second;
                    initial_ = cat->initial_category(static_cast<int>(cats_.size()));
                    emit categoriesChanged();
                }
                return;
            }
            if (it != sec_cats_.end()) {
                cats_ = with_rec(it->second, sec);
                initial_ = lead(cats_);
                emit categoriesChanged();
                return;
            }
            cats_.clear();
            emit categoriesChanged();
            set_status("Loading categories...");
            std::string label = sec == "movies" ? "All movies" : "All shows";
            work("section", seq_, [cat, sec, label](Payload& p) {
                p.name = sec;
                p.cats = {cat_row(ALL_ID, label), cat_row(FAV_ID, "\xE2\x98\x85 Favourites"),
                          cat_row(CONT_ID, "Continue watching")};
                const Json more = cat->vod_categories(sec);
                if (more.is_array())
                    for (const auto& c : more.items()) p.cats.push_back(c);
            });
        });
    }
    Q_INVOKABLE void toggleVodFavourite(int index) {
        guarded("toggleVodFavourite", [&] {
            const Json* item = items.row(index);
            const auto cat = catalog();
            if (!item || !cat) return;
            std::string sec = py_str(item->get("kind")) == "movie" ? "movies" : "shows";
            bool on = cat->vod_fav_toggle(sec, *item);
            items.setFav(index, on);
            emit toast(qs((on ? "Added to favourites: " : "Removed from favourites: ") + py_str(item->get("name"))));
        });
    }
    // the sort bar
    QString vodSortName() const { return vod_sort_ == "added" ? QString() : qs(sort_label(vod_sort_)); }
    QVariantList vodSortLabels() const {
        QVariantList l;
        for (const auto& s : VOD_SORTS) l.push_back(qs(s.second));
        return l;
    }
    int vodSortIndex() const {
        for (size_t i = 0; i < VOD_SORTS.size(); i++)
            if (VOD_SORTS[i].first == vod_sort_) return static_cast<int>(i);
        return 0;
    }
    bool vodSortable() const {
        return (section_ == "movies" || section_ == "shows") && vod_cat_ != CONT_ID && vod_cat_ != REC_ID &&
               !is_fav_id(Json(vod_cat_));
    }
    Q_INVOKABLE void setVodSortIndex(int i) {
        guarded("setVodSortIndex", [&] {
            if (i < 0 || i >= static_cast<int>(VOD_SORTS.size()) || VOD_SORTS[i].first == vod_sort_) return;
            vod_sort_ = VOD_SORTS[i].first;
            emit vodSortChanged();
            if (!vod_cat_.empty() && vod_cat_ != CONT_ID && vod_cat_ != REC_ID && (section_ == "movies" || section_ == "shows"))
                loadCategory(qs(vod_cat_));
        });
    }
    Q_INVOKABLE void cycleVodSort() {
        guarded("cycleVodSort", [&] {
            setVodSortIndex((vodSortIndex() + 1) % static_cast<int>(VOD_SORTS.size()));
            emit toast(qs("Sorted by: " + sort_label(vod_sort_)));
        });
    }
    // what the screen shows about the chosen film or show
    QVariantMap detail() const { return to_variant(detail_).toMap(); }
    Q_INVOKABLE void loadDetail(int index) {
        guarded("loadDetail", [&] {
            const Json* item_p = items.row(index);
            const auto cat = catalog();
            if (!item_p || !cat) return;
            const Json item = *item_p;
            std::string key = py_str(item.get("kind")) + "|" + item.get("id").dump();
            detail_id_ = key;
            detail_index_ = index;
            Json raw = Json::object();
            for (const char* k : {"plot", "cast", "director", "genre", "duration", "backdrop", "rating", "year"})
                raw.set(k, item.find(k) ? item.get(k) : Json(""));
            raw.set("title", Json(vod_name(py_str(item.get("name")))));
            raw.set("icon", item.get("icon"));
            std::string ext = upper_ascii(item.get("ext").truthy() ? py_str(item.get("ext")) : "");
            raw.set("file", Json(ext));
            Json rows = Json::array();
            if (item.get("ext").truthy()) {
                Json r = Json::object();
                r.set("label", Json("Container"));
                r.set("value", Json(ext));
                rows.push(r);
            }
            raw.set("fileRows", rows);
            if (pref("imdb") == "on") raw.set("rating", Json(""));  // only IMDb's is shown
            auto cached = detail_cache_.find(key);
            if (cached != detail_cache_.end()) {
                const Json c = cached->second;
                for (const auto& kv : c.members()) raw.set(kv.first, kv.second);
            }
            detail_raw_ = raw;
            publish_detail();
            if (cached != detail_cache_.end()) return;
            std::shared_ptr<tmdb::Tmdb> tm = tmdb_client("info");
            bool movie = py_str(item.get("kind")) == "movie";
            if (!movie && !tm) return;
            const Json base = detail_raw_;
            std::string mode = pref("tmdbmode");
            imdb_maybe_update();
            const std::string imdb_path = pref("imdb") == "on" ? imdb_file() : std::string();
            const std::string imdb_titles = imdb_titles_file(), imdb_saved = imdb_saved_file();
            const double provider_rating = py_float(or_(item.get("rating"), Json(0))).value_or(0.0);
            work("detail", ++detail_seq_, [this, cat, item, key, movie, tm, base, mode, imdb_path, imdb_titles, imdb_saved, provider_rating](Payload& p) {
                Json got = Json::object();
                if (movie) {
                    try {
                        got = cat->vod_detail(item);
                    } catch (const std::exception&) {
                        got = Json::object();
                    }
                }  // a panel without vod_info
                std::string imdb_rating;
                std::string y = cp_prefix(py_str(or_(base.get("year"), or_(got.get("year"), Json("")))), 4);
                std::optional<long long> year;
                if (y.size() == 4 && std::all_of(y.begin(), y.end(), [](char ch) { return ch >= '0' && ch <= '9'; })) year = std::stoll(y);
                // IMDb's number for this title, found the same way as for the poster: its own title list, then what TMDB said before, then
                // a strict TMDB search (asked once and remembered). No match means no rating.
                std::string imdb_tt;
                bool asked_before = false;
                if (imdb_path.size()) {
                    try {
                        imdb::Ratings ratings(imdb_path);
                        imdb::Titles titles(imdb_titles);
                        auto [title, ty] = tmdb::search_title(Json(py_str(item.get("name"))));
                        // the year from the film's own info when it has one (better than the list's), else the list's, else the name's
                        std::optional<long long> iy = year;
                        if (!iy) {
                            std::string iys = cp_prefix(py_str(item.get("year")), 4);
                            if (iys.size() == 4 && std::all_of(iys.begin(), iys.end(), [](char ch) { return ch >= '0' && ch <= '9'; })) iy = std::stoll(iys);
                        }
                        std::string why;
                        imdb_tt = titles.match(!movie, title, iy ? iy : ty, provider_rating, &ratings, &why);
                        if (diagnostics()) {
                            std::string line = "IMDb: page for '" + py_str(item.get("name")) + "' (list year '" + py_str(item.get("year")) + "'): searched '" + title + "' " +
                                               (iy ? std::to_string(*iy) : ty ? std::to_string(*ty) + " (from the name)" : std::string("no year")) + ": " + why;
                            post([this, line] { log_line(line); });
                        }
                        if (imdb_tt.empty()) {
                            auto sv = imdb::load_saved(imdb_saved);
                            auto f = sv.find(ItemModel::key_of(item));
                            if (f != sv.end()) {
                                asked_before = true;
                                if (f->second != "-") imdb_tt = f->second;
                            }
                        }
                    } catch (const std::exception&) {
                    }
                    if (imdb_tt.empty() && !asked_before && tm) {
                        try {
                            std::optional<long long> iy = year;
                            if (!iy) {
                                std::string iys = cp_prefix(py_str(item.get("year")), 4);
                                if (iys.size() == 4 && std::all_of(iys.begin(), iys.end(), [](char ch) { return ch >= '0' && ch <= '9'; })) iy = std::stoll(iys);
                            }
                            imdb_tt = tm->imdb_id(movie ? "movie" : "tv", Json(py_str(item.get("name"))), iy, provider_rating);
                            std::lock_guard<std::mutex> lk(imdb_mx_);
                            if (imdb_saved_loaded_) imdb_saved_[ItemModel::key_of(item)] = imdb_tt.empty() ? "-" : imdb_tt;
                            imdb::append_saved(imdb_saved, ItemModel::key_of(item), imdb_tt);
                        } catch (const std::exception& e) {
                            std::string w = e.what();
                            post([this, w] { tmdb_problem(w); });
                        }
                    }
                }
                if (imdb_path.size() && !imdb_tt.empty()) {  // what the page settled is kept: the lists (sorting, posters) use it from now on
                    const std::string k = ItemModel::key_of(item);
                    auto sv = imdb::load_saved(imdb_saved);
                    auto f = sv.find(k);
                    if (f == sv.end() || f->second != imdb_tt) {
                        imdb::append_saved(imdb_saved, k, imdb_tt);
                        std::lock_guard<std::mutex> lk(imdb_mx_);
                        if (imdb_saved_loaded_) imdb_saved_[k] = imdb_tt;
                    }
                }
                if (tm) {
                    try {
                        Json tmj = tm->for_title(movie ? "movie" : "tv", py_str(item.get("name")), year, item.get("tmdb"));
                        const Json merged_in = merged(base, got);
                        got = merged(got, tmdb::merge_detail(merged_in, tmj, mode));
                    } catch (const std::exception& e) {
                        std::string w = e.what();
                        post([this, w] { tmdb_problem(w); });
                    }
                }
                if (imdb_path.size() && !imdb_tt.empty()) {  // IMDb's own rating, when its file is here
                    auto r = imdb::Ratings(imdb_path).rating(imdb_tt);
                    if (r && *r > 0) imdb_rating = fmt_printf("%.1f", *r);
                }
                if (imdb_path.size()) {
                    got.set("rating", Json(imdb_rating));  // IMDb's, or nothing
                    // the page knows more than the poster (the year, above all): the poster shows what the page found
                    const std::string pk = ItemModel::key_of(item);
                    post([this, pk, imdb_rating] {
                        if (pref("imdb") != "on") return;
                        items.imdb_rating[pk] = imdb_rating;
                        if (!imdb_flush_.isActive()) imdb_flush_.start();
                        // sorted by IMDb's rating: a title whose rating the page changed goes to where it now belongs
                        if (vod_sort_ == "rating" && vod_cat_ != REC_ID) {
                            const Json* cur = items.row(detail_index_);
                            if (cur && ItemModel::key_of(*cur) == pk && py_str(cur->get("imdbr")) != imdb_rating) {
                                const int slot = detail_index_;  // you stay where you are in the list; the title moves, the next one takes its place
                                if (items.rerate_row(pk, imdb_rating) >= 0) {
                                    emit listMoved(slot);
                                    QTimer::singleShot(0, this, [this, slot] { loadDetail(slot); });
                                }
                            }
                        }
                    });
                }
                p.obj = got;
                p.name = key;
            });
        });
    }
    // IMDb ratings on the poster grid: a poster that comes into view asks for its rating (looked up in the background, newest first,
    // and kept for the run); until it is found, and when it cannot be, the poster shows no rating at all.
    Q_PROPERTY(int imdbRev READ imdbRev NOTIFY imdbChanged)
    int imdbRev() const { return imdb_rev_; }
    Q_INVOKABLE bool imdbWant(int index) {
        if (pref("imdb") != "on" || imdb_busy_) return false;  // (while the lists are coming, the posters wait)
        const Json* r = items.row(index);
        if (!r) return false;
        const std::string k = ItemModel::key_of(*r);
        if (items.imdb_rating.count(k) || imdb_asked_.count(k)) return false;
        if (!imdb::Ratings(imdb_file()).have()) return false;  // the file is still coming
        auto tm = tmdb_client("info");  // may be none: the title list does most of the work, TMDB only places what it could not
        imdb_asked_.insert(k);
        ImdbJob j;
        j.key = k;
        j.kind = py_str(r->get("kind")) == "movie" ? "movie" : "tv";
        j.name = py_str(r->get("name"));
        j.year = py_str(r->get("year"));
        j.provider = py_float(or_(r->get("rating"), Json(0))).value_or(0.0);
        {
            std::lock_guard<std::mutex> lk(imdb_mx_);
            imdb_jobs_.push_back(j);
            while (imdb_jobs_.size() > 400) {  // local matches are quick; posters that scrolled away long ago ask again if they come back
                imdb_asked_.erase(imdb_jobs_.front().key);
                imdb_jobs_.pop_front();
            }
        }
        imdb_pump(tm);
        return true;
    }
    struct ImdbJob {
        std::string key, kind, name, year;
        double provider = 0;
    };
    std::deque<ImdbJob> imdb_jobs_;  // to be matched in the title list (quick)
    std::deque<ImdbJob> imdb_slow_;  // the list could not place these: TMDB is asked (slow), after the quick ones
    std::unordered_map<std::string, std::string> imdb_saved_;  // key -> "tt..." or "-": what TMDB answered before (loaded from disk)
    bool imdb_saved_loaded_ = false;
    std::mutex imdb_mx_;
    std::set<std::string> imdb_asked_;
    bool imdb_running_ = false;
    int imdb_rev_ = 0;
    QTimer imdb_flush_;
    void imdb_pump(const std::shared_ptr<tmdb::Tmdb>& tm) {
        if (imdb_running_) return;
        imdb_running_ = true;
        const std::string path = imdb_file(), tpath = imdb_titles_file(), spath = imdb_saved_file();
        workers_.run([this, tm, path, tpath, spath] {
            imdb::Ratings ratings(path);
            imdb::Titles titles(tpath);
            const bool have_titles = titles.have();
            // debug mode: one line for each poster with how it was settled (or why it stays blank)
            auto dbg = [this](const ImdbJob& j, const std::string& what) {
                if (!diagnostics()) return;
                std::string line = "IMDb: " + j.kind + " '" + j.name + "' (provider year '" + j.year + "', rating " + fmt_printf("%.1f", j.provider) + "): " + what;
                post([this, line] { log_line(line); });
            };
            for (;;) {
                ImdbJob j;
                bool slow = false;
                {
                    std::lock_guard<std::mutex> lk(imdb_mx_);
                    if (!imdb_jobs_.empty()) {
                        j = imdb_jobs_.back();  // the poster that came into view last
                        imdb_jobs_.pop_back();
                    } else if (tm && !imdb_slow_.empty()) {
                        j = imdb_slow_.back();
                        imdb_slow_.pop_back();
                        slow = true;
                    } else {
                        break;
                    }
                    if (!imdb_saved_loaded_) {
                        imdb_saved_ = imdb::load_saved(spath);
                        imdb_saved_loaded_ = true;
                    }
                }
                std::string found, tt;
                bool failed = false, later = false;
                std::string why;
                try {
                    std::optional<long long> year;
                    std::string y = cp_prefix(j.year, 4);
                    if (y.size() == 4 && std::all_of(y.begin(), y.end(), [](char ch) { return ch >= '0' && ch <= '9'; })) year = std::stoll(y);
                    if (!slow) {
                        auto [title, ty] = tmdb::search_title(Json(j.name));
                        std::string why = have_titles ? "" : "the title list is not on this device";
                        {  // what a film page settled (or TMDB said) comes first
                            std::lock_guard<std::mutex> lk(imdb_mx_);
                            auto f = imdb_saved_.find(j.key);
                            if (f != imdb_saved_.end() && f->second != "-") {
                                tt = f->second;
                                dbg(j, "saved answer: " + tt);
                            }
                        }
                        if (have_titles && tt.empty()) tt = titles.match(j.kind == "tv", title, year ? year : ty, j.provider, &ratings, &why);
                        if (diagnostics())
                            dbg(j, "searched '" + title + "' " + (year ? std::to_string(*year) : ty ? std::to_string(*ty) + " (from the name)" : std::string("no year")) +
                                       ": " + why);
                        if (tt.empty()) {
                            std::lock_guard<std::mutex> lk(imdb_mx_);
                            auto f = imdb_saved_.find(j.key);
                            if (f != imdb_saved_.end()) {
                                if (f->second != "-") tt = f->second;  // asked of TMDB before
                                dbg(j, f->second == "-" ? "TMDB was asked before and could not tell either: blank" : "TMDB said before: " + f->second);
                            } else if (tm) {
                                imdb_slow_.push_back(j);
                                later = true;
                                dbg(j, "not in the list: waiting to ask TMDB");
                                while (imdb_slow_.size() > 80) {
                                    std::string k = imdb_slow_.front().key;
                                    imdb_slow_.pop_front();
                                    post([this, k] { imdb_asked_.erase(k); });
                                }
                            }
                        }
                    } else {
                        tt = tm->imdb_id(j.kind, Json(j.name), year, j.provider);
                        dbg(j, tt.empty() ? "asked TMDB: no sure match" : "asked TMDB: " + tt);
                        std::lock_guard<std::mutex> lk(imdb_mx_);
                        imdb_saved_[j.key] = tt.empty() ? "-" : tt;
                        imdb::append_saved(spath, j.key, tt);
                    }
                    if (!tt.empty()) {
                        if (auto r = ratings.rating(tt); r && *r > 0) found = fmt_printf("%.1f", *r);
                        dbg(j, found.empty() ? tt + " has no rating in the ratings file: blank" : tt + " shows " + found);
                    }
                } catch (const std::exception& e) {
                    failed = true;
                    why = e.what();
                    dbg(j, std::string("TMDB did not answer: ") + e.what());
                }
                if (later) continue;  // not known yet: the poster stays as it is until TMDB has been asked
                post([this, j, found, failed, why] {
                    if (failed) {  // TMDB is not answering: ask again later, not now
                        imdb_asked_.erase(j.key);
                        tmdb_problem(why);
                    } else {
                        items.imdb_rating[j.key] = found;
                        if (!imdb_flush_.isActive()) imdb_flush_.start();
                    }
                });
                if (failed) {
                    std::lock_guard<std::mutex> lk(imdb_mx_);
                    for (auto* q : {&imdb_jobs_, &imdb_slow_}) {
                        for (auto& e : *q) {
                            std::string k = e.key;
                            post([this, k] { imdb_asked_.erase(k); });
                        }
                        q->clear();
                    }
                    break;
                }
            }
            post([this, tm] {
                imdb_running_ = false;
                bool more;
                {
                    std::lock_guard<std::mutex> lk(imdb_mx_);
                    more = !imdb_jobs_.empty() || (tm && !imdb_slow_.empty());
                }
                if (more) imdb_pump(tm);  // something came in while it was finishing
            });
        });
    }
    Q_INVOKABLE bool movieInfoFor(int index) {
        const Json* item = items.row(index);
        return item && py_str(item->get("kind")) == "movie" && pref("movieinfo") == "on";
    }
    Q_INVOKABLE QString previewUrl(int index) {
        const Json* ch = model.rows().row(index);
        const auto cat = catalog();
        if (!ch || !cat) return QString();
        return qs(cat->url(ch->get("id")));
    }
    // playing a film, or a show's episodes
    Q_INVOKABLE void playItem(int index) {
        guarded("playItem", [&] {
            const Json* item = items.row(index);
            if (!item || !catalog()) return;
            if (py_str(item->get("kind")) == "series") {
                openSeries(index);
                return;
            }
            zap_rows_.clear();
            zap_idx_ = -1;
            cont_pending_ = std::make_pair(std::string("movies"), without_fav(*item));
            start_url(catalog()->vod_url(item->get("id"), ext_of(*item)), py_str(item->get("name")), true);
        });
    }
    Q_INVOKABLE QVariantList continueOptions(int index) {
        const Json* item = items.row(index);
        if (!item || !catalog()) return {};
        if (py_str(item->get("kind")) == "series") return {};  // a show opens its episodes, on the one watched last
        return resume_choices(catalog()->vod_url(item->get("id"), ext_of(*item)));
    }
    Q_INVOKABLE QString continueTitle(int index) {
        const Json* item = items.row(index);
        if (!item) return "Continue watching";
        std::string ep = item->get("_ep").truthy() ? py_str(item->get("_ep")) : "";
        std::string name = py_str(item->get("name"));
        return qs(py_str(item->get("kind")) == "series" && !ep.empty() ? name + "\n" + ep : name);
    }
    Q_INVOKABLE void playItemFrom(int index, const QString& mode_q) {
        guarded("playItemFrom", [&] {
            std::string mode = ss(mode_q);
            const Json* item_p = items.row(index);
            if (!item_p || !catalog()) return;
            const Json item = *item_p;
            bool series = py_str(item.get("kind")) == "series";
            if (mode == "episodes" || (series && !item.get("_url").truthy())) {
                openSeries(index);
                return;
            }
            std::string url = series ? py_str(item.get("_url")) : catalog()->vod_url(item.get("id"), ext_of(item));
            std::string title = series ? (item.get("_ep").truthy() ? py_str(item.get("_ep")) : py_str(item.get("name")))
                                       : py_str(item.get("name"));
            Json e = resume_store().get(url);
            zap_rows_.clear();
            zap_idx_ = -1;
            Json row = without_fav(item);
            cont_pending_ = std::make_pair(std::string(series ? "shows" : "movies"), row);
            if (series) series_item_ = row;
            double at = mode == "resume" && e.is_object() ? std::max(0.0, num_of(e.get("pos")) - 5.0) : 0.0;
            start_url(url, title, true, at);
        });
    }
    Q_INVOKABLE void openSeries(int index) {
        guarded("openSeries", [&] {
            const Json* item_p = items.row(index);
            const auto cat = catalog();
            if (!item_p || !cat) return;
            const Json item = *item_p;
            series_ = py_str(item.get("name"));
            series_id_ = item.get("id");
            series_item_ = without_fav(item);
            set_status("Loading episodes of " + series_ + "...");
            Json sid = item.get("id");
            std::shared_ptr<tmdb::Tmdb> tm = tmdb_client("eps");
            std::string mode = pref("tmdbmode");
            const Json sitem = series_item_;
            work("episodes", 0, [this, cat, sid, tm, mode, sitem](Payload& p) {
                Json eps = cat->episodes(sid);  // also learns the series' trailer
                {
                    std::string problem;
                    eps = tmdb_episodes(tm, mode, sitem, eps, problem);
                    if (!problem.empty()) post([this, problem] { tmdb_problem(problem); });
                }
                Json o = Json::object();
                o.set("id", sid);
                o.set("eps", eps);
                const Json tr = cat->trailers();
                o.set("trailer", tr.find(py_str(sid)) ? tr.get(py_str(sid)) : Json(""));
                p.obj = o;
            });
        });
    }
    // ---- the library: where you left off, and the recordings ----
    Q_INVOKABLE QVariantList libraryRows(const QString& mode_q) {
        std::string mode = ss(mode_q);
        std::vector<Json> rows;
        auto kind_label = [](const std::string& k) {
            return k == "movie" ? "Film" : k == "episode" ? "Episode" : k == "recording" ? "Recording" : "";
        };
        lib::ResumeStore& store = resume_store();
        if (mode == "continue") {
            for (const auto& e : store.items()) {
                double dur = num_of(or_(e.get("dur"), Json(0))), pos = num_of(e.get("pos"));
                std::string at = dur > 0 ? lib::clock(pos) + " of " + lib::clock(dur) : "at " + lib::clock(pos);
                Json r = Json::object();
                r.set("id", e.get("url"));
                r.set("title", e.get("title"));
                r.set("sub", Json(std::string(kind_label(py_str(e.get("kind")))) + "  \xC2\xB7  " + at + "  \xC2\xB7  " +
                                  day_text(num_of(or_(e.get("at"), Json(0))))));
                r.set("progress", Json(dur > 0 ? pos / dur : 0.0));
                rows.push_back(r);
            }
            return to_list(rows);
        }
        for (const auto& r : list_recordings(rec_dir(), rec_)) {
            std::vector<std::string> bits{day_text(r.when), human_size(static_cast<double>(r.size))};
            Json e = store.get(r.path);
            double dur = e.is_object() ? num_of(or_(e.get("dur"), Json(0))) : 0.0;
            if (r.active)
                bits.push_back("recording now");
            else if (e.is_object())
                bits.push_back("stopped at " + lib::clock(num_of(e.get("pos"))));
            std::string sub;
            for (size_t i = 0; i < bits.size(); i++) sub += (i ? "  \xC2\xB7  " : "") + bits[i];
            Json o = Json::object();
            o.set("id", Json(r.path));
            o.set("title", Json(r.title));
            o.set("sub", Json(sub));
            o.set("progress", Json(e.is_object() && dur > 0 ? num_of(e.get("pos")) / dur : 0.0));
            rows.push_back(o);
        }
        return to_list(rows);
    }
    Q_INVOKABLE QString libraryNote(const QString& mode) {
        if (ss(mode) == "recordings") return qs("Folder: " + prefs::tidy_path(rec_dir(), home_dir()));
        return "Newest first. Playing one carries on from where you stopped.";
    }
    Q_INVOKABLE bool libraryPlay(const QString& mode, const QString& ident) {
        bool ok = false;
        guarded("libraryPlay", [&] { ok = library_play(ss(mode), ss(ident), false); });
        return ok;
    }
    Q_INVOKABLE bool libraryPlayStart(const QString& mode, const QString& ident) {
        bool ok = false;
        guarded("libraryPlayStart", [&] { ok = library_play(ss(mode), ss(ident), true); });
        return ok;
    }
    Q_INVOKABLE QVariantList libraryOptions(const QString& mode, const QString& ident) {
        (void)ident;
        if (ss(mode) != "recordings") return {};
        std::vector<Json> out;
        auto opt = [&](const std::string& id, const std::string& label, bool danger) {
            Json o = Json::object();
            o.set("id", Json(id));
            o.set("label", Json(label));
            o.set("danger", Json(danger));
            out.push_back(o);
        };
        opt("play", "Play", false);
        opt("start", "Play from the start", false);
        opt("delete", "Delete this recording", true);
        for (auto [days, label] : {std::make_pair(7, "a week"), std::make_pair(30, "a month")}) {
            size_t n = old_recordings(days).size();
            if (n) opt("older" + std::to_string(days), "Delete " + std::to_string(n) + " older than " + label, true);
        }
        size_t n = old_recordings(0).size();
        if (n > 1) opt("all", "Delete all " + std::to_string(n) + " recordings", true);
        return to_list(out);
    }
    Q_INVOKABLE int libraryPrune(const QString& action_q) {
        int n = 0;
        guarded("libraryPrune", [&] {
            std::string a = ss(action_q);
            int days = a == "older7" ? 7 : a == "older30" ? 30 : a == "all" ? 0 : -1;
            if (days < 0) return;
            for (const auto& r : old_recordings(days)) {
                std::error_code ec;
                if (std::filesystem::remove(r.path, ec)) {
                    resume_store().remove(r.path);
                    n++;
                }
            }
            emit toast(qs("Deleted " + std::to_string(n) + " recording" + (n == 1 ? "" : "s")));
        });
        return n;
    }
    Q_INVOKABLE void libraryRemove(const QString& mode_q, const QString& ident_q) {
        guarded("libraryRemove", [&] {
            std::string mode = ss(mode_q), ident = ss(ident_q);
            if (mode == "recordings") {
                if (rec_ == ident) {
                    emit toast("Still recording: stop it first");
                    return;
                }
                std::error_code ec;
                if (!std::filesystem::remove(ident, ec)) {
                    emit toast(qs("Could not delete it: " + ec.message()));
                    return;
                }
                emit toast("Recording deleted");
            } else
                emit toast("Removed from the list");
            resume_store().remove(ident);
        });
    }
    Q_INVOKABLE QVariantList episodeOptions(int index) {
        if (index < 0 || index >= static_cast<int>(eps_.size()) || !catalog()) return {};
        const Json& e = eps_[index];
        return resume_choices(catalog()->episode_url(e.get("id"), ext_of(e)));
    }
    Q_INVOKABLE void playEpisodeFrom(int index, const QString& mode) { playEpisode(index, mode); }
    Q_INVOKABLE void playEpisode(int index, const QString& mode_q = "resume") {
        guarded("playEpisode", [&] {
            std::string mode = ss(mode_q);
            if (index < 0 || index >= static_cast<int>(eps_.size()) || !catalog()) return;
            const Json e = eps_[index];
            char nums[48];
            std::snprintf(nums, sizeof nums, " S%02lld", static_cast<long long>(e.get("season").number()));
            char ep[32];
            std::snprintf(ep, sizeof ep, "E%02lld ", static_cast<long long>(e.get("num").number()));
            std::string title = series_ + nums + ep + py_str(e.find("raw_title") ? e.get("raw_title") : e.get("title"));
            zap_rows_.clear();
            zap_idx_ = -1;
            if (series_item_.is_object()) cont_pending_ = std::make_pair(std::string("shows"), series_item_);
            std::string url = catalog()->episode_url(e.get("id"), ext_of(e));
            Json r = resume_store().get(url);
            double at = mode != "start" && r.is_object() && num_of(r.get("pos")) >= 35.0
                            ? std::max(0.0, num_of(r.get("pos")) - 5.0)
                            : 0.0;
            start_url(url, title, true, at);
        });
    }
    Q_INVOKABLE QVariantList refreshedEpisodes() {
        if (eps_.empty() || !catalog() || series_id_.is_null()) return {};
        try {
            eps_ = mark_episodes(eps_, series_id_);
        } catch (const std::exception& e) {
            log_line(std::string("episodes: could not mark them again: ") + e.what());
        }
        return to_list(eps_);
    }
    Q_INVOKABLE int episodeLastIndex() { return eps_found_; }
    Q_INVOKABLE int episodeStart() { return eps_start_; }
    Q_INVOKABLE QString seriesRating() {
        if (pref("imdb") == "on") {  // only IMDb's (what the grid found for this show), or nothing
            if (!series_item_.is_object()) return QString();
            auto it = items.imdb_rating.find(ItemModel::key_of(series_item_));
            return it == items.imdb_rating.end() ? QString() : qs(it->second);
        }
        return qs(series_item_.is_object() && series_item_.get("rating").truthy() ? py_str(series_item_.get("rating")) : "");
    }
    Q_INVOKABLE QString seriesIcon() {
        return qs(series_item_.is_object() && series_item_.get("icon").truthy() ? py_str(series_item_.get("icon")) : "");
    }
    // trailers: the address to offer; playing one needs yt-dlp, which this build does not drive yet
    Q_INVOKABLE QString trailerFor(const QString& title_q, const QString& year_q, const QString& provider_q) {
        std::string mode = pref("trailers");
        if (mode == "off") return QString();
        std::string provider = ss(provider_q);
        if (!provider.empty()) return provider_q;
        if (mode != "on") return QString();
        std::string title = ss(title_q), year = ss(year_q);
        std::string name = title.empty() ? "" : py_strip(strip_parens(vod_name(title)));
        if (name.empty()) return QString();
        return qs("ytsearch:" + name + (year.empty() ? "" : " " + cp_prefix(year, 4)) + " official trailer");
    }
    Q_INVOKABLE QString seriesTrailer() {
        return trailerFor(qs(vod_name(series_)),
                          qs(series_item_.is_object() ? py_str(or_(series_item_.get("year"), Json(""))) : ""),
                          qs(series_trailer_raw_));
    }
    bool trailerOn() const { return trailer_on_ && playing_; }
    bool trailerBusy() const { return trailer_busy_; }
    QString trailerError() const { return qs(trailer_error_); }
    Q_INVOKABLE void logLine(const QString& t) { log_line(ss(t)); }  // the screens can write to the log
    Q_INVOKABLE void clearTrailerError() { set_trailer_error(""); }
    Q_INVOKABLE bool steadyPlay() const {
        return playing_ && vod_ && got_frame_ && !paused_ && !jump_to_ && !held_() && back_pending_ <= 0;
    }  // the picture is simply playing: the bar may carry on between mpv's reports
    Q_INVOKABLE void playTrailer(const QString& url) {
        guarded("playTrailer", [&] { play_trailer(ss(url)); });
    }
    Q_INVOKABLE void setFullScreen(bool on) {
        ui_full_ = on;
        if (on && afr_pending_ > 0) match_rate(afr_pending_);
    }  // the screens say whether the picture now fills the window
    Q_INVOKABLE void uiLog(const QString& text) { log_line("ui: " + ss(text)); }
    Q_INVOKABLE void keyLog(int key, const QString& where) {
        char b[32];
        std::snprintf(b, sizeof b, "0x%x", key);
        log_line(std::string("key ") + b + " not used in " + ss(where));
    }
    Q_INVOKABLE bool isCurrent(int index) {
        const Json* ch = model.rows().row(index);
        if (!ch || !playing_ || vod_ || !cur_) return false;
        // the same channel by its id, whether one side holds it as a number and the other as text (the history keeps text)
        bool same = py_eq(cur_->get("id"), ch->get("id")) || py_str(cur_->get("id")) == py_str(ch->get("id"));
        if (!same)
            log_line("not the playing channel: row " + std::to_string(index) + " '" + py_str(ch->get("name")) + "' id " +
                     py_str(ch->get("id")) + ", playing '" + py_str(cur_->get("name")) + "' id " + py_str(cur_->get("id")));
        return same;
    }
    Q_INVOKABLE double stepCursor(int index, double t, int direction) {
        auto got = step_cursor(model.rows().blocks(index), t, direction);
        return got ? *got : -1.0;
    }
    Q_INVOKABLE void toggleFavourite(int index) {
        guarded("toggleFavourite", [&] {
            const Json* ch = model.rows().row(index);
            if (ch) toggle_fav(*ch);
        });
    }
    Q_INVOKABLE void toggleCurrentFavourite() {
        guarded("toggleCurrentFavourite", [&] {
            toggle_playing();
            emit playerChanged();
        });
    }
    Q_INVOKABLE QVariantList trackList(const QString& kind_q) {
        std::string kind = ss(kind_q);
        if (kind == "favs") return to_list(fav_rows());
        if (kind == "ext") {
            ext_ = external_list();
            std::vector<Json> rows;
            for (size_t i = 0; i < ext_.size(); i++) {
                Json r = Json::object();
                r.set("id", Json(static_cast<int64_t>(i)));
                r.set("on", Json(false));
                r.set("label", Json(ext_[i].name));
                rows.push_back(r);
            }
            if (rows.empty()) {
                Json r = Json::object();
                r.set("id", Json(-1));
                r.set("on", Json(false));
                r.set("label", Json("No other player found (VLC, mpv, Celluloid\xE2\x80\xA6)"));
                rows.push_back(r);
            }
            return to_list(rows);
        }
        if (kind == "info") {
            // mpv answers each property on the thread that asks, and while it is busy with a frame the asker waits: on the window
            // thread that is the whole window stuttering once a second. So the numbers are read on a worker thread and this hands
            // back the last set (the first time, or when they are old, one quick read so the tab is not empty).
            Json props;
            std::string kept;
            double kept_at = 0;
            {
                std::lock_guard<std::mutex> g(info_mx_);
                kept = info_dump_;
                kept_at = info_at_;
            }
            if (kept.empty() || mono() - kept_at > 3) {
                props = player_->stream_props();
                std::lock_guard<std::mutex> g(info_mx_);
                info_dump_ = props.dump();
                info_at_ = mono();
            } else {
                if (auto j = Json::parse(kept))
                    props = *j;
                else
                    props = Json::object();
                if (!info_busy_.exchange(true)) {
                    workers_.run([this] {
                        try {
                            std::string d = player_->stream_props().dump();
                            std::lock_guard<std::mutex> g(info_mx_);
                            info_dump_ = d;
                            info_at_ = mono();
                        } catch (...) {
                        }
                        info_busy_ = false;
                    });
                }
            }
            props.set("measured_fps", Json(fps_est_ != 0 ? fps_est_ : measure_fps()));
            if (hw_.size()) props.set("hwdec_current", Json(hw_));
            props.set("hwdec_wanted", Json(player_->hwdec()));
            return to_list(stream_info_rows(props));
        }
        if (kind == "audio" || kind == "sub" || kind == "video") {
            QVariantList l;
            for (const auto& r : player_->track_options_for(kind)) l << to_variant(r);
            if (kind == "audio") {  // two settings for this video only
                const prefs::Pairs* oc = prefs::own_choices("normalise");
                const prefs::Setting* ns = prefs::by_id("normalise");
                std::string norm = player_->norm(), nname = norm;
                double db = player_->centre();
                for (const auto& c : (oc ? *oc : ns->choices))
                    if (c.first == norm) nname = c.second;
                QVariantMap a;
                a["id"] = LEVEL_ROW;
                a["on"] = false;
                a["label"] = qs("Volume levelling: " + nname);
                l << a;
                QVariantMap b;
                b["id"] = BOOST_ROW;
                b["on"] = false;
                b["label"] = qs("Dialogue boost (5.1): " + (db == 0 ? std::string("Off") : "+" + afr::fmt_g(db) + " dB"));
                l << b;
            }
            return l;
        }
        return {};
    }
    Q_INVOKABLE void selectTrack(const QString& kind, int tid) {
        guarded("selectTrack", [&] {
            std::string k = ss(kind);
            if (k == "favs")
                fav_pick(tid, cur_ ? *cur_ : Json());
            else if (k == "ext")
                open_external(tid);
            else if (k == "info")
                return;
            else if (tid == LEVEL_ROW || tid == BOOST_ROW)
                audio_once(tid);
            else if (k == "audio" || k == "sub" || k == "video") {
                if (!vod_ || k == "video")
                    player_->select_track(k, tid);
                else {
                    emit toast(qs(k == "audio" ? "Changing the audio track..." : "Changing the subtitles..."));
                    player_->select_track(k, tid);
                }  // a film is read again from the server: a moment of stillness
            }
        });
    }
    static constexpr int LEVEL_ROW = -101, BOOST_ROW = -102;  // the audio menu's own rows
    void audio_once(int tid) {                                // Enter on a levelling row: the next choice, for this video only
        std::string norm = player_->norm();
        double db = player_->centre();
        if (tid == LEVEL_ROW) {
            std::vector<std::string> ids;
            for (const auto& c : prefs::by_id("normalise")->choices) ids.push_back(c.first);
            auto it = std::find(ids.begin(), ids.end(), norm);
            norm = it == ids.end() ? ids[0] : ids[(static_cast<size_t>(it - ids.begin()) + 1) % ids.size()];
        } else {
            std::vector<double> ids;
            for (const auto& c : prefs::by_id("centre")->choices) ids.push_back(std::strtod(c.first.c_str(), nullptr));
            auto it = std::find(ids.begin(), ids.end(), db);
            db = it == ids.end() ? 0.0 : ids[(static_cast<size_t>(it - ids.begin()) + 1) % ids.size()];
        }
        player_->set_audio_once(norm, db);
        emit toast("This video only - Settings keeps your usual choice");
    }
    // ---- the live-TV extras: catch-up, rewind, recording ----
    QVariantMap catchupView() {
        QVariantMap out;
        if (!vod_ && back_pending_ > 0 &&
            cur_) {  // a live channel being wound back past what is kept: the bar is already over an earlier programme
            double wall = wall_now() - behind();
            out["wall"] = wall;
            out["behind"] = behind();
            out["title"] = "";
            out["start"] = 0.0;
            out["stop"] = 0.0;
            Json p = prog_at(cur_->get("id"), wall);
            if (p.is_object()) {
                out["title"] = qs(py_str(or_(p.get("title"), Json(""))));
                out["start"] = p.get("start").number();
                out["stop"] = p.get("stop").number();
            }
            return out;
        }
        if (!(catchup_ && vod_)) return out;
        double pos;
        auto held = held_();
        if (jump_to_)
            pos = *jump_to_;  // a skip being made: the bar is already there
        else if (held)
            pos = *held - catchup_base();  // made, mpv still on its way
        else
            pos = pos_;
        double wall = catchup_->t0 + pos;
        out["wall"] = wall;
        out["behind"] = std::max(0.0, wall_now() - wall);
        out["title"] = "";
        out["start"] = 0.0;
        out["stop"] = 0.0;
        Json p = prog_at(catchup_->ch.get("id"), wall);
        if (p.is_object()) {
            out["title"] = qs(py_str(or_(p.get("title"), Json(""))));
            out["start"] = p.get("start").number();
            out["stop"] = p.get("stop").number();
        }
        return out;
    }
    double behind() const { return behind_raw() + back_pending_; }
    double rewindPending() const { return back_pending_; }
    bool recording() const { return !rec_.empty(); }
    // Is this row's catch-up programme (start..stop) the one already playing? Then the screen only goes full, with no restart.
    Q_INVOKABLE bool catchupPlaying(int index, double start, double stop) {
        const Json* ch = model.rows().row(index);
        if (!ch || !playing_ || !catchup_ || !vod_ || !cur_) return false;
        if (!(py_eq(cur_->get("id"), ch->get("id")) || py_str(cur_->get("id")) == py_str(ch->get("id")))) return false;
        double wall = catchup_->t0 + std::max(pos_, last_pos_);  // where the picture is, as a clock time
        return start - 5 <= wall && wall < stop + 5;
    }
    Q_INVOKABLE void playCatchup(int index, double start, double stop, const QString& title) {
        guarded("playCatchup", [&] {
            const auto cat = catalog();
            const Json* ch = model.rows().row(index);
            if (!cat || !ch || !Catalog::archive_days(*ch)) {
                emit toast("This channel has no catch-up");
                return;
            }
            if (start > wall_now() - 30) {
                emit toast("That has not been shown yet");
                return;
            }
            Json c = *ch;
            archive_play(c, start, stop, py_str(c.get("name")), ss(title));
        });
    }
    Q_INVOKABLE void seekWall(double wall) {  // go to the moment `wall` (a clock time) in the catch-up playing
        guarded("seekWall", [&] {
            if (!(catchup_ && vod_)) return;
            double target = wall - catchup_->t0;
            if (!catchup_jump(target)) player_->seek_to(std::max(0.0, target));
        });
    }
    Q_INVOKABLE bool commitSeek() {  // OK pressed while a scrub is waiting: go now
        bool did = false;
        guarded("commitSeek", [&] {
            if (!jump_to_ && back_pending_ <= 0) return;
            jump_timer_.stop();
            flush_jump();
            did = true;
        });
        return did;
    }
    Q_INVOKABLE void seekBy(double secs) {
        guarded("seekBy", [&] { seek_by(secs); });
    }
    Q_INVOKABLE void seekTo(double secs) {
        guarded("seekTo", [&] {
            if (catchup_ && vod_) {
                secs -= catchup_base();  // the bar speaks in programme time
                if (catchup_jump(secs)) return;
                secs = std::max(0.0, secs);
            }
            if (vod_ && catchup_)
                player_->seek_to(std::max(0.0, secs));
            else if (vod_ && dur_ > 0)
                player_->seek_to(std::max(0.0, std::min(secs, dur_)));
        });
    }
    Q_INVOKABLE void goLive() {
        guarded("goLive", [&] {
            if (cur_ && (!vod_ || catchup_)) {
                hold_.reset();
                back_pending_ = 0;
                catchup_.reset();
                vod_ = false;
                Json c = *cur_;
                play(c, zap_rows_, zap_idx_, zap_cat_);
            }
        });
    }
    Q_INVOKABLE void toggleRecord() {
        guarded("toggleRecord", [&] {
            if (!rec_.empty()) {
                stop_recording();
                return;
            }
            if (!playing_) return;
            std::string folder = rec_dir();
            std::string path = folder + "/" + record_name(title_);
            std::error_code ec;
            std::filesystem::create_directories(folder, ec);
            if (ec) {
                emit toast(qs("Can't record: " + ec.message()));
                return;
            }
            if (player_->record(path)) {
                rec_ = path;
                emit playerChanged();
                emit toast(qs("Recording to " + plat::native_path(path)));
                std::string limit = pref("reclimit");
                if (!limit.empty() && std::all_of(limit.begin(), limit.end(), [](char c) { return c >= '0' && c <= '9'; }))
                    QTimer::singleShot(std::stoi(limit) * 1000, this, [this, path] {
                        if (rec_ == path) stop_recording("Recording stopped: the time limit was reached");
                    });
            } else
                emit toast("Can't record this stream");
        });
    }
    // ---- favourite lists: the manage screen and the menus ----
    QVariantList searchRows() { return to_list(search_rows()); }
    Q_INVOKABLE QVariantList channelFavRows(int index) {
        const Json* ch = model.rows().row(index);
        if (!ch || !catalog()) return {};
        return to_list(fav_rows_for(*ch));
    }
    Q_INVOKABLE void channelFavPick(int index, int tid) {
        guarded("channelFavPick", [&] {
            const Json* ch = model.rows().row(index);
            if (ch) fav_pick(tid, *ch);
        });
    }
    Q_INVOKABLE QVariantList favLists() {
        const auto cat = catalog();
        if (!cat) return {};
        std::vector<Json> out;
        int i = 0;
        for (const auto& g : cat->fav_lists()) {
            Json r = Json::object();
            r.set("id", Json(g));
            r.set("name", Json(Catalog::fav_label(g)));
            r.set("count", Json(static_cast<int64_t>(cat->fav_items(g).size())));
            r.set("main", Json(i++ == 0));
            out.push_back(r);
        }
        return to_list(out);
    }
    Q_INVOKABLE QVariantList favItems(const QString& group) {
        const auto cat = catalog();
        if (!cat) return {};
        std::vector<Json> out;
        for (const auto& c : cat->fav_channels(ss(group))) {
            Json r = Json::object();
            r.set("id", c.get("id"));
            r.set("name", c.get("name"));
            r.set("icon", Json(logo_dir_->pick(py_str(c.get("name")), py_str(or_(c.get("icon"), Json(""))))));
            out.push_back(r);
        }
        return to_list(out);
    }
    Q_INVOKABLE int favShift(const QString& group, const QVariant& ident, int delta) {
        int r = -1;
        guarded("favShift", [&] {
            if (catalog()) r = catalog()->fav_shift(ss(group), from_variant(ident), delta);
        });
        return r;
    }
    Q_INVOKABLE int favRemove(const QString& group, const QVariantList& ids) {
        int n = 0;
        guarded("favRemove", [&] {
            if (catalog()) {
                std::vector<Json> v;
                for (const auto& i : ids) v.push_back(from_variant(i));
                n = catalog()->fav_remove_many(ss(group), v);
            }
            fav_sync();
        });
        return n;
    }
    Q_INVOKABLE int favMoveTo(const QVariantList& ids, const QString& source, const QString& target) {
        int n = 0;
        guarded("favMoveTo", [&] {
            if (catalog()) {
                std::vector<Json> v;
                for (const auto& i : ids) v.push_back(from_variant(i));
                n = catalog()->fav_move_many(v, ss(source), ss(target));
            }
            fav_sync();
        });
        return n;
    }
    Q_INVOKABLE QString favNew(const QString& name = "") {
        std::string made;
        guarded("favNew", [&] {
            if (catalog()) made = catalog()->fav_new(ss(name));
            fav_sync();
        });
        return qs(made);
    }
    Q_INVOKABLE bool favRename(const QString& old_name, const QString& new_name) {
        bool ok = false;
        guarded("favRename", [&] {
            ok = catalog() && catalog()->fav_rename(ss(old_name), ss(new_name));
            fav_sync();
        });
        return ok;
    }
    Q_INVOKABLE bool favDelete(const QString& group) {
        bool ok = false;
        guarded("favDelete", [&] {
            ok = catalog() && catalog()->fav_delete(ss(group));
            fav_sync();
        });
        return ok;
    }
    Q_INVOKABLE void favDone() {  // the manage screen closed: show the lists as they are now
        guarded("favDone", [&] {
            const auto cat = catalog();
            if (!cat || section_ != "tv") return;
            std::vector<Json> keep;
            for (const auto& c : cats_)
                if (py_str(c.get("id")).rfind(FAV_LIST, 0) != 0) keep.push_back(c);
            std::vector<Json> lists;
            std::set<std::string> ids;
            auto names = cat->fav_lists();
            for (size_t i = 1; i < names.size(); i++)
                if (!cat->fav_items(names[i]).empty()) {
                    Json r = Json::object();
                    r.set("id", Json(FAV_LIST + names[i]));
                    r.set("name", Json("\xE2\x98\x85 " + Catalog::fav_label(names[i])));
                    lists.push_back(r);
                    ids.insert(FAV_LIST + names[i]);
                }
            size_t at = 0;
            for (size_t i = 0; i < keep.size(); i++)
                if (py_str(keep[i].get("id")) == FAV_ID) {
                    at = i + 1;
                    break;
                }
            std::vector<Json> merged(keep.begin(), keep.begin() + static_cast<long>(at));
            merged.insert(merged.end(), lists.begin(), lists.end());
            merged.insert(merged.end(), keep.begin() + static_cast<long>(at), keep.end());
            cats_ = merged;
            sec_cats_["tv"] = cats_;
            if (cat_.rfind(FAV_LIST, 0) == 0 && !ids.count(cat_)) cat_ = FAV_ID;
            emit categoriesChanged();
            if (is_fav_id(Json(cat_))) loadChannels(qs(cat_));
        });
    }
    // ---- search: channels, films, shows and the guide, in sections ----
    Q_INVOKABLE void warmSearch() {
        const auto cat = catalog();
        if (cat) search_worker_.run([cat] { cat->warm_search(); });
    }
    Q_INVOKABLE void searchAll(const QString& query_q, const QString& scope_q = "all") {
        guarded("searchAll", [&] {
            std::string q = py_strip(ss(query_q)), scope = ss(scope_q);
            const auto cat = catalog();
            bool one = scope == "channels" || scope == "movies" || scope == "shows" || scope == "epg";
            std::vector<std::string> kinds =
                one ? std::vector<std::string>{scope} : std::vector<std::string>{"channels", "movies", "shows", "epg"};
            int seq = ++search_seq_;
            // Typing on in the same kind of search: the rows already shown stay until the new ones arrive (a section at a time).
            // Clearing them first showed bare section headers for a moment, then rebuilt every row, which looked like flashing.
            const bool keep = cp_len(q) >= 2 && cat && !search_.q.empty() && search_.kinds == kinds;
            Search next;
            if (keep) next.rows = std::move(search_.rows);
            search_ = std::move(next);
            if (cp_len(q) < 2 || !cat) {
                emit searchChanged();
                return;
            }
            search_.q = q;
            search_.kinds = kinds;
            search_.pending = std::set<std::string>(kinds.begin(), kinds.end());
            emit searchChanged();
            size_t lim = one ? 200 : 40;
            search_worker_.run([this, cat, q, kinds, one, lim, seq] {
                for (const auto& kind : kinds) {
                    if (seq != search_seq_.load()) return;
                    double t0 = mono();
                    std::vector<Json> rows;
                    try {
                        if (kind == "channels")
                            rows = cat->search(q, lim);
                        else if (kind == "movies")
                            rows = cat->search_vod("movies", q, lim);
                        else if (kind == "shows")
                            rows = cat->search_vod("shows", q, lim);
                        else {
                            const Json r = cat->search_guide(q, one ? 200 : 60, !one);
                            rows = r.items();
                        }
                    } catch (const std::exception& e) {
                        log_line("search " + kind + " failed: " + e.what());
                        rows.clear();
                    }
                    char b[32];
                    std::snprintf(b, sizeof b, "%.2f", mono() - t0);
                    log_line("search " + kind + " '" + q + "': " + std::to_string(rows.size()) + " in " + b + "s");
                    post([this, seq, kind, rows = std::move(rows)] {
                        if (seq != search_seq_.load()) return;
                        search_.rows[kind] = rows;
                        search_.pending.erase(kind);
                        emit searchChanged();
                    });
                }
            });
        });
    }
    // Play (or open) a search result: a channel, a programme's channel, a film, or a show's episodes.
    // a film found by the search: its own page (when the film page is on), which reads the film from the item list, so the list
    // holds just this film
    Q_INVOKABLE bool openSearchMovie(int index) {
        bool ok = false;
        guarded("openSearchMovie", [&] {
            if (pref("movieinfo") != "on") return;
            auto it = search_.rows.find("movies");
            if (it == search_.rows.end() || index < 0 || index >= static_cast<int>(it->second.size())) return;
            Json row = without_fav(it->second[index]);
            row.set("kind", Json("movie"));
            items.setRows(ItemList({row}));
            ok = true;
        });
        return ok;
    }
    Q_INVOKABLE void openSearchResult(const QString& kind_q, int index) {
        guarded("openSearchResult", [&] {
            std::string kind = ss(kind_q);
            const auto cat = catalog();
            auto it = search_.rows.find(kind);
            if (!cat || it == search_.rows.end() || index < 0 || index >= static_cast<int>(it->second.size())) return;
            const std::vector<Json> rows = it->second;
            const Json r = rows[index];
            if (kind == "channels")
                play(r, rows, index, SEARCH_ID);
            else if (kind == "epg") {
                Json ch = r.get("channel");
                if (r.get("start").number() < wall_now() - 60 && Catalog::archive_days(ch) &&
                    archive_play(ch, r.get("start").number(), r.get("stop").number(), py_str(ch.get("name")),
                                 py_str(r.get("title"))))
                    return;
                play(ch, {ch}, 0, SEARCH_ID);
            } else if (kind == "movies") {
                zap_rows_.clear();
                zap_idx_ = -1;
                Json row = without_fav(r);
                row.set("kind", Json("movie"));
                cont_pending_ = std::make_pair(std::string("movies"), row);
                start_url(cat->vod_url(r.get("id"), ext_of(r)), py_str(r.get("name")), true);
            } else if (kind == "shows") {
                series_ = py_str(r.get("name"));
                series_id_ = r.get("id");
                series_item_ = without_fav(r);
                series_item_.set("kind", Json("series"));
                set_status("Loading episodes of " + series_ + "...");
                Json sid = r.get("id");
                work("episodes", 0, [cat, sid](Payload& p) {
                    Json o = Json::object();
                    o.set("id", sid);
                    o.set("eps", cat->episodes(sid));
                    o.set("trailer", Json(""));
                    p.obj = o;
                });
            }
        });
    }
    Q_INVOKABLE void search(const QString& query_q) {  // the old single search: the channels that match, as a list
        guarded("search", [&] {
            std::string q = py_strip(ss(query_q));
            const auto cat = catalog();
            if (q.empty() || !cat) return;
            if (section_ != "tv") {
                section_ = "tv";
                emit sectionChanged();
            }
            cat_ = SEARCH_ID;
            seq_++;
            set_status("Searching for " + q + "...");
            work("chans", seq_, [cat, q](Payload& p) { p.rows = cat->search(q); });
        });
    }

    // ---- playlists ----
    Q_INVOKABLE QVariantMap playlistDetails(const QString& pid) {
        QVariantMap m;
        PlaylistStore st(store_);
        const Json* p = st.get(ss(pid));
        auto f = [&](const char* k, const char* d = "") { return qs(p ? py_str(or_(p->get(k), Json(d))) : std::string(d)); };
        if (!p) return m;
        m["id"] = pid;
        m["name"] = f("name");
        m["kind"] = f("kind", "xtream");
        m["server"] = f("server");
        m["username"] = f("username");
        m["password"] = f("password");
        m["mac"] = f("mac");
        m["epg_url"] = f("epg_url");
        m["refresh"] = f("refresh", "never");
        return m;
    }
    Q_INVOKABLE void submitSource(const QString& kind, const QString& server, const QString& user, const QString& password,
                                  const QString& name, const QString& mac, const QString& epg, const QString& refresh) {
        guarded("submitSource", [&] {
            check_and_keep("", ss(kind), ss(server), ss(user), ss(password), ss(name), ss(mac), ss(epg), ss(refresh));
        });
    }
    Q_INVOKABLE void submitPlaylist(const QString& server, const QString& user, const QString& password, const QString& name) {
        submitSource("auto", server, user, password, name, "", "", "never");
    }
    Q_INVOKABLE void updateSource(const QString& pid, const QString& kind, const QString& server, const QString& user,
                                  const QString& password, const QString& name, const QString& mac, const QString& epg,
                                  const QString& refresh) {
        guarded("updateSource", [&] {
            check_and_keep(ss(pid), ss(kind), ss(server), ss(user), ss(password), ss(name), ss(mac), ss(epg), ss(refresh));
        });
    }
    Q_INVOKABLE void switchPlaylist(const QString& pid) {
        guarded("switchPlaylist", [&] {
            if (!activate_playlist(store_, ss(pid))) return;
            leave_source();
            emit playlistsChanged();
            begin_load(ss(pid));
        });
    }
    Q_INVOKABLE void removePlaylist(const QString& pid_q) {
        guarded("removePlaylist", [&] {
            std::string pid = ss(pid_q);
            bool was = false, found = false;
            for (const auto& r : playlist_rows(store_))
                if (py_str(r.get("id")) == pid) {
                    found = true;
                    was = r.get("active").truthy();
                }
            if (!found) return;
            std::string now = remove_playlist(store_, pid);
            emit playlistsChanged();
            if (!was) return;  // another one is in use: nothing to reload
            leave_source();
            if (!now.empty()) {
                begin_load(now);
                return;
            }
            open_seq_++;
            set_source(nullptr);
            seq_++;
            cats_.clear();
            sec_cats_.clear();
            open_.clear();
            emit categoriesChanged();
            model.setRows({}, {});
            items.setRows({});
            set_status("No playlist left. Add one.");
            emit setupNeeded("No playlist left. Add one.");
        });
    }
    Q_INVOKABLE void setGuideDay(int day) { model.setDay(day); }
    Q_INVOKABLE int archiveDays(int index) {
        const Json* r = model.rows().row(index);
        return r ? Catalog::archive_days(*r) : 0;
    }

#include "backend/accessors.inc"  // Small accessors: the player, close, forgetting cached settings

signals:
    void imdbChanged();
    void favChanged();
    void vodSortChanged();
    void episodesReady(const QString& title, const QVariantList& list);
    void categoriesChanged();
    void statusChanged();
    void playbackEnded();
    void tracksChanged();
    void rowsWillChange();  // the list is about to be redrawn with the same rows: keep the selection
    void nowPlaying(int index);
    void notice(const QString& text);
    void toast(const QString& text);
    void listMoved(int index);  // the list is sorted by rating and one title moved (the page corrected its rating): follow it
    void sectionChanged();
    void detailChanged();
    void playerChanged();
    void tickChanged();
    void scrubMoved();
    void playbackStarted();
    void setupNeeded(const QString& why);
    void setupResult(bool ok, const QString& why);
    void rowsChanged();
    void groupByChanged();
    void loadingChanged();
    void importChanged();
    void updateChanged();
    void logosChanged();
    void searchChanged();
    void settingsChanged();
    void playlistsChanged();
    void frameChanged();
    void themeChanged();
    void layoutChanged();
    void decoderChanged();
    void epgShiftChanged();
    void accentChanged();
    void videoScaleChanged();
    void guideHoldChanged();

private:
    // What a worker thread hands back to the window thread.
    struct Payload {
        std::string name;
        std::vector<Json> cats, rows, favids;
        ItemList list;  // "items": rows, sorted and marked
        Json obj;
        std::shared_ptr<Source> source;
        std::string text;
    };

    Args args_;
    QSettings& qs_;
    QtSettings store_;
    std::shared_ptr<Source> source_;
    std::vector<Json> cats_;
    int initial_ = 0, pending_ = 0;
    std::atomic<int> seq_{0}, detail_seq_{0};  // the newest list and the newest film details asked for
    std::string status_ = "Connecting...", problem_, section_ = "tv", cat_;
    std::map<std::string, std::vector<Json>> sec_cats_;
    std::map<std::string, std::string> open_;
    std::set<std::string> favs_;
    std::map<std::string, long long> counts_;
    QVariantList logos_;
    std::string logos_for_;
    std::atomic<bool> imp_on_{false}, imp_skip_{false};
    std::string imp_text_;
    double imp_frac_ = 0;
    std::unique_ptr<logos::LogoFolder> logo_dir_;
    std::unique_ptr<EpgFetcher<std::string, Json>> fetcher_, week_fetcher_;
    std::function<std::unique_ptr<HttpTransport>()> http_factory_;
    std::atomic<bool> shutting_down_{false};
    mutable std::map<std::string, std::string> pref_cache_;
    QTimer history_timer_;
    bool resumed_ = false, private_ = false, closed_ = false;
    // Searches run one at a time. Slow film details never hold up a list, and a provider that hangs never holds up opening another.
    Workers workers_, search_worker_{1}, detail_workers_{4}, open_workers_{4};

#include "backend/playback.inc"               // Playback state: what is playing, pausing, seeking, stalls and ending
#include "backend/guide.inc"                  // The guide: how old it may get, refreshing it, checking extra links
#include "backend/live_extras.inc"            // Live-TV extras: catch-up, rewinding, recording (internals)
#include "backend/search_and_favourites.inc"  // Search and favourites (internals)
#include "backend/films_and_shows.inc"        // Films and shows (internals)
#include "backend/update.inc"             // Updates: the check, the dialog's state, download and install (internals)
#include "backend/library.inc"                // The library, recommendations, TMDB and the settings files (internals)
#include "backend/desktop.inc"  // Desktop integration: refresh-rate matching, keep-awake, the GPU monitor, autostart, the window icon, trailers
#include "backend/diagnostics.inc"  // Debug mode: the window-thread watcher and the graphics-card note
#include "backend/settings.inc"     // Settings (internals)
#include "backend/playlists.inc"    // Favourites and playlists (internals)
#include "backend/categories.inc"   // Category rows
#include "backend/loading.inc"      // Loading
};

}  // namespace arm
