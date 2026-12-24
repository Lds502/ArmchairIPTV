// ArmchairIPTV, C++ build: the window, the Backend and the QML screens (armchair.py's main()).
// NOT COMPILED OR TESTED YET: it needs Qt 6 and libmpv 2 and is built on the target machine.
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include "../qt/ui_sounds.h"
#include <QFont>
#include <QFontDatabase>
#include <QStringList>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QScreen>
#include <QImageReader>
#include <QSettings>
#include <QSslSocket>
#include <QTimer>
#include <QUrl>
#include <atomic>
#include <clocale>
#include <csignal>
#include <cstring>
#if defined(__GLIBC__)
#include <malloc.h>
#endif
#include <filesystem>

#include "../core/applog.h"
#include "../core/player_logic.h"
#include "../qt/backend.h"
#include "../qt/mpv_video.h"

using namespace arm;

static std::string env_or(const char* name, const std::string& dflt) {
    const char* v = std::getenv(name);
    return v && *v ? v : dflt;
}

// Where the screens (Main.qml and the others) are: ARMCHAIR_QML, a qml folder next to the program, the installed copy, or the
// source folder.
static QString find_qml_dir() {
    QStringList tries;
    if (const char* e = std::getenv("ARMCHAIR_QML")) tries << QString::fromUtf8(e);
    QString here = QCoreApplication::applicationDirPath();
    tries << here + "/qml" << here + "/../share/armchairiptv/qml" << here + "/../qml";
#ifdef ARMCHAIR_QML_DIR
    tries << QStringLiteral(ARMCHAIR_QML_DIR);
#endif
    for (const auto& t : tries)
        if (QFile::exists(t + "/Main.qml")) return QDir(t).absolutePath();
    return {};
}

static Backend* g_backend = nullptr;
// A crash leaves a note in the log: which signal, and where in the program (the names are readable when the program is built with
// -g).
#ifndef _WIN32
#include <execinfo.h>
#include <fcntl.h>
#include <unistd.h>
static int g_crash_fd = -1;
static void on_crash(int sig) {
    if (g_crash_fd >= 0) {
        const char* name = sig == SIGSEGV   ? "SIGSEGV"
                           : sig == SIGABRT ? "SIGABRT"
                           : sig == SIGBUS  ? "SIGBUS"
                           : sig == SIGFPE  ? "SIGFPE"
                                            : "a signal";
        const char head[] = "\n---- CRASH: ";
        ssize_t w = write(g_crash_fd, head, sizeof head - 1);
        (void)w;
        w = write(g_crash_fd, name, std::strlen(name));
        (void)w;
        w = write(g_crash_fd, " ----\n", 6);
        (void)w;
        void* frames[48];
        int n = backtrace(frames, 48);
        backtrace_symbols_fd(frames, n, g_crash_fd);
    }
    std::signal(sig, SIG_DFL);
    std::raise(sig);
}
static void install_crash_note() {
    g_crash_fd = ::open(AppLog::get().path.c_str(), O_WRONLY | O_APPEND | O_CREAT, 0644);
    for (int s : {SIGSEGV, SIGABRT, SIGBUS, SIGFPE}) std::signal(s, on_crash);
}
#else
static void install_crash_note() {}
#endif

static void on_signal(int) {
    if (auto* a = QCoreApplication::instance()) QMetaObject::invokeMethod(a, "quit", Qt::QueuedConnection);
}

int main(int argc, char** argv) {
#if defined(__GLIBC__)
    mallopt(M_ARENA_MAX, 2);  // worker threads share two heaps instead of one each: freed memory can be given back
#endif
    move_old_app_files();  // files of older builds into the one folder, before anything is written
    // the arguments are read before Qt starts: the graphics API must be chosen first
    Args args;
    std::string settings_file, player_mode = "auto";
    bool windowed = false, debug = false;
    {
        std::vector<std::string> a(argv + 1, argv + argc);
        auto val = [&](size_t& i) -> std::string { return i + 1 < a.size() ? a[++i] : std::string(); };
        args.server = env_or("XTREAM_SERVER", "");
        args.user = env_or("XTREAM_USER", "");
        args.password = env_or("XTREAM_PASS", "");
        args.user_agent = env_or("XTREAM_UA", "");
        for (size_t i = 0; i < a.size(); i++) {
            const std::string& k = a[i];
            if (k == "--demo")
                args.demo = true;
            else if (k == "--playlist")
                args.playlist = val(i);
            else if (k == "--settings-file")
                settings_file = val(i);
            else if (k == "--server")
                args.server = val(i);
            else if (k == "--user")
                args.user = val(i);
            else if (k == "--password")
                args.password = val(i);
            else if (k == "--user-agent")
                args.user_agent = val(i);
            else if (k == "--windowed")
                windowed = true;
            else if (k == "--debug")
                debug = true;
            else if (k == "--hwdec")
                arm::plat::set_env("ARMCHAIR_HWDEC", val(i).c_str());
            else if (k == "--player")
                player_mode = val(i);
            else if (k == "--help" || k == "-h") {
                std::puts(
                    "ArmchairIPTV\n  --demo  --playlist NAME  --settings-file FILE  --server URL --user U --password P  --user-agent UA\n  --windowed  --debug (the stutter checks and extra log lines; also ARMCHAIR_DEBUG=1, or an empty file named debug in the app folder)  --hwdec NAME  --player auto|embed|window");
                return 0;
            }
        }
        if (!args.server.empty() && (args.user.empty() || args.password.empty())) {
            std::fputs("--server needs --user and --password\n", stderr);
            return 2;
        }
    }
    std::string mark = env_or("ARMCHAIR_EMBED_MARK", app_dir() + "/embed-crash");
    // An AppImage has no separate mpv program to fall back to (only libmpv is packed), so a crash marker never switches it to
    // window mode: that would leave a start with no picture at all, and the next start the same.
    bool in_appimage = std::getenv("APPIMAGE") != nullptr;
    auto choice = choose_player(player_mode, true, std::filesystem::exists(mark) && !in_appimage);
    arm::init_diagnostics(debug);  // before anything that checks it starts
    args.embedded = choice.first == "embed";
    if (args.embedded) QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);

    QGuiApplication app(argc, argv);
    app.setApplicationName("armchairiptv");
    std::setlocale(LC_NUMERIC, "C");  // libmpv insists on it
    if (args.embedded)
        mpv_video_state().marker = mark;  // written only once the screens have loaded (below): a crash while drawing the first
                                          // frames counts, a broken screen file does not
    qmlRegisterType<MpvVideo>("Armchair", 1, 0, "MpvVideo");

    // The settings are dopeIPTV's own file (so playlists, favourites and history are shared with it): its organisation name is
    // the folder. ARMCHAIR_ORG overrides it: look in ~/.config for the folder dopeIPTV uses.
    QString org = QString::fromStdString(env_or("ARMCHAIR_ORG", "dopeiptv"));
    std::unique_ptr<QSettings> settings =
        settings_file.empty() ? std::make_unique<QSettings>(org, org)
                              : std::make_unique<QSettings>(QString::fromStdString(settings_file), QSettings::IniFormat);
    {  // fonts the Settings page can offer
        std::vector<std::string> fams;
        for (const QString& f : QFontDatabase::families()) fams.push_back(ss(f));
        prefs::set_fonts(fams);
    }
    Backend backend(args, *settings);
    {  // the typeface from Settings ("default" is the system's), used by every screen from here on
        QString fam = backend.fontFamily();
        if (!fam.isEmpty() && fam != "default") QGuiApplication::setFont(QFont(fam));
    }
    g_backend = &backend;
    backend.model.setBatchMs(backend.lightMode() ? 150 : 80);
    if (args.embedded) {
        auto& S = mpv_video_state();
        S.core = [&backend] { return backend.player()->core(); };
        S.log = [](const std::string& t) { log_line(t); };
    }
    if (!choice.second.empty()) {
        log_line("player: window mode - " + choice.second);
        QTimer::singleShot(2500, &backend, [&backend, why = choice.second] {
            emit backend.notice(qs("The built-in player is off for this start (" + why + "). Restart to try it again."));
        });
    }
    log_line("---- start ---- (C++ build)");
    {  // what the program can do with pictures and secure addresses (a missing plugin shows here)
        std::string tls, fmts;
        for (const QString& b : QSslSocket::availableBackends()) tls += (tls.empty() ? "" : ", ") + b.toStdString();
        for (const QByteArray& f : QImageReader::supportedImageFormats()) fmts += (fmts.empty() ? "" : " ") + f.toStdString();
        log_line(std::string("https: ") + (QSslSocket::supportsSsl() ? "yes" : "NO") +
                 " (backends: " + (tls.empty() ? "none" : tls) + "); picture formats: " + fmts);
    }
    install_crash_note();
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &backend, [&backend] { backend.close(); });

    UiSounds sounds([&backend] { return backend.menuSoundsOn(); }, [&backend] { return backend.menuSoundVolume(); },
                    [&backend] { return backend.videoFillsScreen(); }, [](const std::string& t) { log_line(t); });
    sounds.start(app_dir() + "/sounds");

    QQmlApplicationEngine engine;
    QQmlContext* ctx = engine.rootContext();
    ctx->setContextProperty("backend", &backend);
    ctx->setContextProperty("channelModel", &backend.model);
    ctx->setContextProperty("itemModel", &backend.items);
    ctx->setContextProperty("startFullscreen", !windowed);
    ctx->setContextProperty("debugUi", arm::diagnostics());
    QString qml = find_qml_dir();
    if (qml.isEmpty()) {
        std::fputs("Can't find the screens (Main.qml). Put the qml folder next to the program, or set ARMCHAIR_QML.\n", stderr);
        return 1;
    }
    log_line("screens loaded from " + ss(qml));
    engine.load(QUrl::fromLocalFile(qml + "/Main.qml"));
    if (engine.rootObjects().isEmpty()) {
        mpv_video_state().mark(false);
        return 1;
    }
    if (args.embedded) mpv_video_state().mark(true);
    backend.start();
#ifdef _WIN32
    {  // While the Start menu or the screenshot tool has the focus, Windows can show the window's other drawing buffer: the
       // screen before this one. Drawing the
        // window again as it loses and regains the focus puts the right picture in both buffers.
        auto* w = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
        if (w) {
            auto redraw = [w] {
                for (int ms : {0, 60, 250}) QTimer::singleShot(ms, w, [w] { w->update(); });
            };
            QObject::connect(&app, &QGuiApplication::applicationStateChanged, w, redraw);
            QObject::connect(w, &QWindow::activeChanged, w, redraw);
        }
    }
#endif
    if (args.embedded) {  // every ten seconds while a video plays: how the drawing is going (the same lines as the Python app)
        auto* win = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
        static std::atomic<long long> swaps{0};
        if (win) QObject::connect(win, &QQuickWindow::frameSwapped, win, [] { swaps++; }, Qt::DirectConnection);
        auto* stats = new QTimer(&app);
        stats->setInterval(10000);
        QObject::connect(stats, &QTimer::timeout, &app, [&backend, win] {
            static long long l_asked = 0, l_drew = 0, l_swaps = 0;
            static double l_secs = 0, l_wait = 0, l_gpu = 0, l_at = 0;
            auto& S = mpv_video_state();
            long long asked = S.asked, drew = S.rendered, sw = swaps;
            double secs = S.render_secs, wait = S.wait_secs, gpu = S.gpu_secs, now = steady_secs();
            long long da = asked - l_asked, dd = drew - l_drew, ds = sw - l_swaps;
            double dsecs = secs - l_secs, dwait = wait - l_wait, dgpu = gpu - l_gpu, dt = l_at > 0 ? now - l_at : 10.0;
            l_asked = asked;
            l_drew = drew;
            l_swaps = sw;
            l_secs = secs;
            l_wait = wait;
            l_gpu = gpu;
            l_at = now;
            if (!backend.playing() || dt <= 0) return;
            char b[320];
            if (arm::diagnostics()) {  // the four figures lines are for debug mode; the freeze report below always runs
                QScreen* scr = win ? win->screen() : nullptr;
                std::snprintf(
                    b, sizeof b,
                    "screen: window %dx%d, scale %.2f, display %dx%d at %.0f Hz, video drawn at %dx%d, Qt swapped %.1f frames a second, an offered picture waited %.0f ms to be drawn",
                    win ? win->width() : 0, win ? win->height() : 0, win ? win->devicePixelRatio() : 0.0,
                    scr ? scr->size().width() : 0, scr ? scr->size().height() : 0, scr ? scr->refreshRate() : 0.0, S.width.load(),
                    S.height.load(), ds / dt, dd ? dwait / dd * 1000 : 0.0);
                log_line(b);
                if (S.want_finish() && dd) {
                    std::snprintf(b, sizeof b, "gpu: each picture took %.1f ms to draw, start to finish", dgpu / dd * 1000);
                    log_line(b);
                }
                std::snprintf(b, sizeof b, "drawing: mpv offered %.1f a second, %.1f drawn, %.1f ms in each", da / dt, dd / dt,
                              dd ? dsecs / dd * 1000 : 0.0);
                log_line(b);
                log_line("playback: " + backend.playback_line());
            }
            // Nothing drawn for a whole ten seconds while a video plays: say what the window and mpv were doing (the picture has
            // frozen before with no other sign)
            static double l_pos = -2;
            double pos = backend.time_pos_now();
            if (ds / dt < 1.0 && da / dt < 1.0 && !backend.paused()) {
                std::snprintf(
                    b, sizeof b,
                    "FROZEN: no picture drawn for %.0f s. window: visible %d, exposed %d, active %d, visibility %d, app state %d. the mpv position moved %.1f s since the last check",
                    dt, win ? int(win->isVisible()) : -1, win ? int(win->isExposed()) : -1, win ? int(win->isActive()) : -1,
                    win ? int(win->visibility()) : -1, int(QGuiApplication::applicationState()),
                    (pos >= 0 && l_pos >= 0) ? pos - l_pos : -1.0);
                log_line(b);
                log_line("FROZEN: " + backend.freeze_line());
            }
            l_pos = pos;
        });
        stats->start();
    }
    if (args.embedded)
        QTimer::singleShot(6000, &app, [] {
            if (!mpv_video_state().context_made) mpv_video_state().mark(false);
        });
    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);
    QTimer pump;
    pump.start(500);
    QObject::connect(&pump, &QTimer::timeout, [] {});  // lets the signal handler's queued quit run
    int code = app.exec();
    if (args.embedded) {  // libmpv hangs in terminate while a render context is alive and the scene is gone: leave without it
        backend.close();
        mpv_video_state().mark(false);
        settings->sync();
        log_line("---- exit ----");
        std::_Exit(code);
    }
    return code;
}
