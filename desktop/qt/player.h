// mpv (armchair.py's Player): libmpv's client API, with an event thread that turns mpv's events into Qt signals.
// Embedded: no window of its own, the scene draws it (qt/mpv_video.h). Window: mpv's own fullscreen window; keys pressed there
// come back as signals. NOT COMPILED OR TESTED YET: it needs Qt 6 and libmpv 2 and is built with the application.
#pragma once
#include <QCoreApplication>
#include <QObject>
#include <QThread>
#include <QString>
#include <QVariant>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <system_error>
#include <thread>
#include <vector>
#include <mpv/client.h>
#include "../core/applog.h"
#include "../core/player_logic.h"
#include "../core/prefs.h"
#include "qjson.h"

namespace arm {

inline const char* REFUSED_TEXT_ =
    "Your provider refused the request (460). Check your VPN, and whether another device or app is using the same account.";
inline const char* VAAPI_DEVICE = "/dev/dri/renderD128";

inline Json node_to_json(const mpv_node& n) {
    switch (n.format) {
    case MPV_FORMAT_STRING: return Json(std::string(n.u.string ? n.u.string : ""));
    case MPV_FORMAT_FLAG: return Json(n.u.flag != 0);
    case MPV_FORMAT_INT64: return Json(static_cast<int64_t>(n.u.int64));
    case MPV_FORMAT_DOUBLE: return Json(n.u.double_);
    case MPV_FORMAT_NODE_ARRAY: {
        Json a = Json::array();
        for (int i = 0; i < n.u.list->num; i++) a.push(node_to_json(n.u.list->values[i]));
        return a;
    }
    case MPV_FORMAT_NODE_MAP: {
        Json o = Json::object();
        for (int i = 0; i < n.u.list->num; i++) o.set(n.u.list->keys[i], node_to_json(n.u.list->values[i]));
        return o;
    }
    default: return Json();
    }
}

// What a Settings value looks like to mpv's option parser
inline std::string opt_str(const Json& v) {
    if (v.type() == Json::Bool) return v.truthy() ? "yes" : "no";
    return py_str(v);
}

inline bool on_path(const std::string& prog) {
    const char* p = std::getenv("PATH");
    if (!p) return false;
    std::string s = p;
#ifdef _WIN32
    const char sep = ';';
#else
    const char sep = ':';
#endif
    size_t a = 0;
    while (a <= s.size()) {
        size_t b = s.find(sep, a);
        if (b == std::string::npos) b = s.size();
        std::filesystem::path f = std::filesystem::path(s.substr(a, b - a)) / prog;
        std::error_code ec;
        if (std::filesystem::is_regular_file(f, ec)) {
            auto pr = std::filesystem::status(f, ec).permissions();
            if ((pr & std::filesystem::perms::owner_exec) != std::filesystem::perms::none) return true;
        }
        a = b + 1;
    }
    return false;
}

// A call into mpv that takes long, named in the log with the thread it ran on. mpv answers from its own thread, so a busy mpv
// holds the caller up: on the window thread that is a hitch in the whole screen ("UI hitch" in the log).
struct SlowCall {
    const char* what;
    const std::string* name;
    double t0;
    SlowCall(const char* w, const std::string* n = nullptr)
        : what(w), name(n),
          t0(diagnostics() ? std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count() : 0) {
    }  // t0 0: debug mode is off
    ~SlowCall() {
        if (t0 == 0) return;
        double ms = (std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count() - t0) * 1000;
        if (ms < 100) return;
        bool window = QCoreApplication::instance() && QThread::currentThread() == QCoreApplication::instance()->thread();
        char b[200];
        std::snprintf(b, sizeof b, "slow mpv call: %s %s took %.0f ms (on the %s thread)", what, name ? name->c_str() : "", ms,
                      window ? "window" : "other");
        log_line(b);
    }
};

class Player : public QObject {
    Q_OBJECT
public:
    bool embedded;
    double start_at = 0;                               // where the next file should begin (seconds)
    std::string ytdl_raw;                              // yt-dlp's options for a trailer (its YouTube sign-in)
    std::string extra_audio;                           // a trailer's sound, when YouTube keeps it apart from the picture
    std::map<std::string, std::string> extra_headers;  // the headers YouTube wants with a trailer's streams
    bool catchup = false;                              // the next file is from the provider's archive
    std::atomic<int> underruns{0};                     // the audio output ran dry, this channel
    std::atomic<double> underrun_at{0};
    bool up_is_next = true;  // Up / Channel+ goes to the NEXT channel, like a TV remote

    explicit Player(const std::string& user_agent = "", bool embedded_ = false, QObject* parent = nullptr)
        : QObject(parent), embedded(embedded_), ua_(user_agent) {}
    ~Player() override { shutdown(); }

    static inline const std::vector<std::string> OBSERVED = {"pause",         "time-pos",     "duration",     "track-list",
                                                             "hwdec-current", "video-params", "audio-params", "container-fps"};
    // Live-stream tuning borrowed from dopeIPTV's own player: a short probe reaches the first frame sooner, and ffmpeg reconnects
    // dropped HTTP streams.
    static std::vector<std::pair<std::string, std::string>> live_opts() {
        return {{"user-agent", "dopeIPTV/1.0"},
                {"network-timeout", "30"},
                {"demuxer-lavf-analyzeduration", "1.0"},  // long enough to find a DVB subtitle track (0.2 missed it)
                {"demuxer-lavf-probesize", "1500000"},
                {"audio-buffer", "0.3"},  // 0.05 ran dry on an HDMI output
                {"video-latency-hacks", "yes"},
                {"cache-pause-initial", "no"},
                {"cache-pause", "no"},
                {"demuxer-lavf-o", LIVE_LAVF_O}};
    }
    static constexpr const char* LIVE_LAVF_O =
        "reconnect=1,reconnect_streamed=1,reconnect_on_network_error=1,reconnect_delay_max=5,fflags=+nobuffer";
    // Kept for rewinding a live channel in the player's controls; cheap drawing: a 4K stream on a small graphics chip has no time
    // for fancy scaling.
    static std::vector<std::pair<std::string, std::string>> embed_opts() {
        return {{"demuxer-max-bytes", "96MiB"},
                {"demuxer-max-back-bytes", "96MiB"},
                {"demuxer-readahead-secs", "20"},
                {"scale", "bilinear"},
                {"dscale", "bilinear"},
                {"cscale", "bilinear"},
                {"correct-downscaling", "no"},
                {"dither-depth", "no"},
                {"deband", "no"},
                {"interpolation", "no"},
                {"hdr-compute-peak", "no"},
                {"opengl-pbo", "yes"}};
    }

    static Machine machine() {
        static std::string env;
        Machine m;
        const char* e = std::getenv("ARMCHAIR_HWDEC");
        if (e) {
            env = e;
            m.env_hwdec = env.c_str();
        }
#ifdef _WIN32
        m.is_windows = true;
#else
        for (const char* p : {"/proc/driver/nvidia", "/dev/nvidiactl", "/sys/module/nvidia"})
            if (std::filesystem::exists(p)) m.nvidia_driver = true;
        m.vaapi_device = std::filesystem::exists(VAAPI_DEVICE);
#endif
        return m;
    }
    std::string hwdec() const { return default_hwdec(decoder_, machine()); }

    // Settings' choices as mpv options: kept for a player yet to be made and set on the running one.
    void set_options(const Json& opts) {
        extra_.clear();
        const Json o = opts;
        for (const auto& kv : o.members()) extra_.push_back({kv.first, opt_str(kv.second)});
        mpv_handle* m = handle();
        if (!m) return;
        for (const auto& kv : extra_) set_prop(m, kv.first, kv.second, "mpv option " + kv.first + "=" + kv.second + " refused");
    }
    // Settings' choice: for every stream from now on.
    void set_audio(const std::string& norm, double centre_db) {
        saved_audio_ = {norm, centre_db};
        set_audio_once(norm, centre_db);
    }
    // For the stream playing now only: the next one starts from Settings'.
    void set_audio_once(const std::string& norm, double centre_db) {
        {
            std::lock_guard<std::mutex> g(af_lock_);
            norm_ = norm;
            centre_ = centre_db;
        }
        apply_af();
    }
    std::string norm() const {
        std::lock_guard<std::mutex> g(af_lock_);
        return norm_;
    }
    double centre() const {
        std::lock_guard<std::mutex> g(af_lock_);
        return centre_;
    }

    void warm_up() { ensure(); }  // start mpv now, so the first Enter does not pay for it
    mpv_handle* core() const {
        std::lock_guard<std::mutex> g(lock_);
        return mpv_;
    }  // the mpv instance if it exists yet (the video surface draws it)

    void set_pause(bool on) {
        if (auto* m = handle()) set_prop(m, "pause", on ? "yes" : "no", "");
    }
    // is mpv idle right now (asked of mpv itself, not taken from an event that may be old)
    bool idle_now() {
        auto* m = handle();
        if (!m) return true;
        int v = 1;
        static const std::string ia = "idle-active";
        SlowCall slow("get", &ia);
        if (mpv_get_property(m, "idle-active", MPV_FORMAT_FLAG, &v) < 0) return true;
        return v != 0;
    }
    void toggle_pause() {
        if (auto* m = handle()) {
            const char* a[] = {"cycle", "pause", nullptr};
            mpv_command(m, a);
        }
    }  // flip what mpv is really doing

    // One of mpv's numbers. Each one asked for can keep the caller waiting while mpv is busy, so the window thread asks for one.
    std::optional<double> number(const std::string& name) {
        mpv_handle* m = handle();
        double v = 0;
        if (!m) return std::nullopt;
        SlowCall slow("get", &name);
        if (mpv_get_property(m, name.c_str(), MPV_FORMAT_DOUBLE, &v) < 0) return std::nullopt;
        return v;
    }

    // (start, end) of the picture already received around the playing point, in the file's own time; (0, 0) when unknown.
    std::pair<double, double> cache_range() {
        auto r = seekable_around();
        return r ? std::make_pair(r->first, r->second) : std::make_pair(0.0, 0.0);
    }
    // Seconds of picture already received behind the playing point (what a rewind can use without asking the provider again).
    double cache_behind() {
        auto r = seekable_around();
        if (!r) return 0.0;
        return std::max(0.0, pos_ - r->first);
    }
    void seek(double secs) { command_if({"seek", fmt_printf("%.17g", secs), "relative"}); }
    void seek_to(double secs) { command_if({"seek", fmt_printf("%.17g", secs), "absolute"}); }
    void stop() { command_if({"stop"}); }

    Json track_list() { return get_json("track-list"); }
    std::vector<Json> track_options_for(const std::string& kind) { return track_options(get_json("track-list"), kind); }
    void select_track(const std::string& kind, int tid) {
        mpv_handle* m = handle();
        const char* prop = kind == "video" ? "vid" : kind == "audio" ? "aid" : kind == "sub" ? "sid" : nullptr;
        if (!m || !prop) return;
        command_if({"set", prop, tid > 0 ? std::to_string(tid) : "no"});
        if (kind == "sub" && tid > 0) command_if({"set", "sub-visibility", "yes"});
    }
    Json stream_props() {
        Json out = Json::object();
        for (const char* name : {"video_params", "video_codec", "video_format", "video_bitrate", "audio_codec_name",
                                 "audio_bitrate", "audio_params", "container_fps", "estimated_vf_fps", "hwdec_current",
                                 "frame_drop_count", "decoder_frame_drop_count", "demuxer_cache_duration", "file_format"})
            out.set(name, get_json(dashed(name)));
        return out;
    }
    Json freeze_props() {  // what mpv is doing, for the log when the picture has stopped being drawn
        Json out = Json::object();
        for (const char* key : {"time_pos", "core_idle", "paused_for_cache", "pause", "seeking", "eof_reached",
                                "cache_buffering_state", "demuxer_cache_duration", "video_codec", "hwdec_current"})
            out.set(key, get_json(dashed(key)));
        return out;
    }
    Json start_props() {  // for the first seconds of a play: how far behind the sound the picture is, and what was dropped
        Json out = Json::object();
        for (const char* key : {"time_pos", "avsync", "frame_drop_count", "vo_delayed_frame_count", "decoder_frame_drop_count",
                                "estimated_vf_fps", "demuxer_cache_duration", "paused_for_cache", "core_idle"})
            out.set(key, get_json(dashed(key)));
        return out;
    }
    Json stats() {  // how playback is going, for the log
        Json out = Json::object();
        for (const char* key : {"container_fps", "estimated_vf_fps", "frame_drop_count", "decoder_frame_drop_count",
                                "vo_delayed_frame_count", "display_fps", "estimated_display_fps", "hwdec_current"})
            out.set(key, get_json(dashed(key)));
        return out;
    }
    bool record(const std::string& path) {  // copy the incoming stream to `path` ("" stops)
        mpv_handle* m = handle();
        if (!m) return false;
        return set_prop(m, "stream-record", path, "") >= 0;
    }
    void set_decoder(std::string choice) {
        static const char* ok[] = {"auto", "vaapi", "vaapi-copy", "nvdec", "nvdec-copy", "no"};
        bool known = false;
        for (auto* o : ok)
            if (choice == o) known = true;
        if (!known) choice = "auto";
        decoder_ = choice;
        mpv_handle* m = handle();
        if (!m) return;
        std::string hw = hwdec();
        if (set_prop(m, "hwdec", hw, "could not change the decoder") < 0) return;
        if (hw.rfind("vaapi", 0) == 0) set_prop(m, "vaapi-device", VAAPI_DEVICE, "could not change the decoder");
    }

    // Ask mpv to choose the decoder again: a stream that began without its set-up data is opened in software, and stays there
    // until it is asked.
    bool retry_hwdec() {
        mpv_handle* m = handle();
        std::string hw = hwdec();
        if (!m || hw == "no") return false;
        set_prop(m, "hwdec", "no", "");
        set_prop(m, "hwdec", hw, "could not try the decoder again");
        return true;
    }

    // any thread
    void play(const std::string& url, const std::string& title_in) {
        std::string title = title_in;
        underruns = 0;
        underrun_logged_ = 0;
        std::string error;
        for (int attempt = 1; attempt <= 2; attempt++) {
            mpv_handle* m = ensure();
            if (norm() != saved_audio_.first || centre() != saved_audio_.second)
                set_audio_once(saved_audio_.first, saved_audio_.second);  // a one-off ends
            {
                std::lock_guard<std::mutex> g(err_lock_);
                last_error_.clear();
            }
            refused_ = false;
            t0_ = now_s();
            first_ = true;
            set_prop(m, "force-media-title", title, "");
            if (embedded) set_pause(false);  // a new channel never starts paused
            // A catch-up that is reconnected starts again from its beginning (the provider ignores where it had got to): the
            // stream layer must not reconnect it either.
            std::string live_o = LIVE_LAVF_O;
            set_prop(m, "demuxer-lavf-o", catchup ? "fflags=+nobuffer" : live_o, "mpv option demuxer-lavf-o refused");
            set_prop(m, "stream-lavf-o", catchup ? "reconnect=0" : live_o.substr(0, live_o.find(",fflags")),
                     "mpv option stream-lavf-o refused");
            set_prop(m, "ytdl-raw-options", ytdl_raw, "");
            {  // A catch-up can start part way through a picture, without the H.264 set-up data (SPS/PPS): a short probe then
               // finds nothing, and mpv sets
                // up the software decoder. A longer look reaches the next full picture first, so the graphics chip can be used.
                auto probe = [&](const char* key, const char* live_value, const char* catchup_value) {
                    std::string v = live_value;
                    for (const auto& kv : extra_)
                        if (kv.first == key) v = kv.second;  // the Settings choice for live
                    set_prop(m, key, catchup ? std::string(catchup_value) : v, "");
                };
                probe("demuxer-lavf-analyzeduration", "1.0", "5");
                probe("demuxer-lavf-probesize", "1500000", "8000000");
            }
            {  // a trailer's separate sound track (and none for anything else)
                command_log(m, {"change-list", "audio-files", "clr", ""}, "mpv audio-files refused");
                if (!extra_audio.empty())
                    command_log(m, {"change-list", "audio-files", "append", extra_audio}, "mpv audio-files refused");
            }
            {  // the headers that go with a trailer's streams (and none for anything else)
                command_log(m, {"change-list", "http-header-fields", "clr", ""}, "mpv http-header-fields refused");
                for (const auto& kv : extra_headers)
                    command_log(m, {"change-list", "http-header-fields", "append", kv.first + ": " + kv.second},
                                "mpv http-header-fields refused");
            }
            set_prop(m, "start", start_at != 0 ? fmt_printf("%.0f", start_at) : "none", "");  // resuming: begin part way in
            start_at = 0;
            int rc = command_rc(m, {"loadfile", url});
            if (rc >= 0) {
                if (embedded) set_pause(false);
                return;
            }
            // A core that was shut down (its window was closed) refuses everything: build a fresh player and try once more.
            error = mpv_error_string(rc);
            log_line("play failed (" + error + "); restarting mpv");
            if (embedded) break;  // its renderer holds it: can't rebuild
            discard(m);
        }
        throw std::runtime_error(error);
    }
    void osd(const std::string& text, int ms = 4000) {
        mpv_handle* m = handle();
        if (!m || embedded) return;  // embedded: the controls say it
        std::string t;
        for (char c : text) {
            t += c;
            if (c == '$') t += '$';
        }
        command_if({"show-text", t, std::to_string(ms)});
    }
    void shutdown() {
        if (embedded) return;  // see main()
        mpv_handle* m;
        {
            std::lock_guard<std::mutex> g(lock_);
            m = mpv_ ? mpv_ : closed_;
            mpv_ = closed_ = nullptr;
        }
        if (m) terminate(m);
    }

signals:
    void zap(int step);
    void last();
    void toggleFav();
    void info();
    void enter();
    void digit(const QString& d);
    void started(double secs);
    void idle(bool on);
    void failed(const QString& why);
    void prop(const QString& name, const QVariant& value);  // embedded: pause, time-pos, ...

private:
    std::string ua_, decoder_ = "auto";
    std::vector<std::pair<std::string, std::string>> extra_;
    mutable std::mutex lock_;
    mpv_handle* mpv_ = nullptr;
    mpv_handle* closed_ = nullptr;  // its window was closed: no longer used, still to be destroyed
    std::thread events_;
    mutable std::mutex af_lock_;  // af_set_, af_known_, norm_ and centre_
    std::atomic<bool> stop_events_{false};
    std::atomic<double> t0_{0};
    std::atomic<bool> first_{false}, refused_{false};
    std::string last_error_;
    std::mutex err_lock_;
    double ref_logged_ = 0;
    std::atomic<double> underrun_logged_{0};
    int ref_skipped_ = 0;
    std::string norm_ = "off";
    double centre_ = 0;
    std::pair<std::string, double> saved_audio_{"off", 0.0};
    std::string af_set_;
    bool af_known_ = false;
    std::atomic<double> pos_{0};

    static double now_s() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
    static std::string dashed(std::string s) {
        for (auto& c : s)
            if (c == '_') c = '-';
        return s;
    }
    mpv_handle* handle() const { return core(); }

    static int set_prop(mpv_handle* m, const std::string& name, const std::string& val, const std::string& what) {
        SlowCall slow("set", &name);
        int rc = mpv_set_property_string(m, name.c_str(), val.c_str());
        if (rc < 0 && !what.empty()) log_line(what + ": " + mpv_error_string(rc));
        return rc;
    }
    static int command_rc(mpv_handle* m, const std::vector<std::string>& args) {
        std::vector<const char*> a;
        for (auto& s : args) a.push_back(s.c_str());
        a.push_back(nullptr);
        SlowCall slow("command", args.empty() ? nullptr : &args[0]);
        return mpv_command(m, a.data());
    }
    static void command_log(mpv_handle* m, const std::vector<std::string>& args, const std::string& what) {
        int rc = command_rc(m, args);
        if (rc < 0) log_line(what + ": " + mpv_error_string(rc));
    }
    void command_if(const std::vector<std::string>& args) {
        if (auto* m = handle()) command_rc(m, args);
    }
    Json get_json(const std::string& name) {
        mpv_handle* m = handle();
        if (!m) return Json();
        mpv_node n;
        SlowCall slow("get", &name);
        if (mpv_get_property(m, name.c_str(), MPV_FORMAT_NODE, &n) < 0) return Json();
        Json j = node_to_json(n);
        mpv_free_node_contents(&n);
        return j;
    }
    std::optional<std::pair<double, double>> seekable_around() {
        mpv_handle* m = handle();
        if (!m) return std::nullopt;
        double pos = 0;
        static const std::string tp = "time-pos";
        SlowCall slow("get", &tp);
        if (mpv_get_property(m, "time-pos", MPV_FORMAT_DOUBLE, &pos) < 0) pos = 0;
        pos_ = pos;
        const Json st = get_json("demuxer-cache-state");
        const Json ranges = st.is_object() ? st.get("seekable-ranges") : Json();
        if (!ranges.is_array()) return std::nullopt;
        for (const auto& r : ranges.items())
            if (r.get("start").number() <= pos && pos <= r.get("end").number() + 0.5)
                return std::make_pair(r.get("start").number(), r.get("end").number());
        return std::nullopt;
    }
    // Volume levelling and dialogue boost: the filter depends on how many channels the stream has, so it is worked out when it
    // changes.
    void apply_af() {
        std::lock_guard<std::mutex> g(af_lock_);
        mpv_handle* m = handle();
        if (!m) return;
        int ch = 0;
        const Json ap = get_json("audio-params");
        if (ap.is_object()) ch = static_cast<int>(py_int(or_(ap.get("channel-count"), Json(0))).value_or(0));
        std::string af = prefs::audio_filter(norm_, centre_, ch);
        if (af_known_ && af == af_set_) return;
        af_set_ = af;
        af_known_ = true;
        set_prop(m, "af", af, "audio filter '" + af + "' refused");
    }

    mpv_handle* make() {
        mpv_handle* m = mpv_create();
        if (!m) throw std::runtime_error("mpv_create failed");
        auto opt = [&](const char* k, const std::string& v) { mpv_set_option_string(m, k, v.c_str()); };
        if (embedded) {  // no window of its own: the scene draws it
            opt("vo", "libmpv");
            opt("hwdec", hwdec());
            opt("idle", "yes");
            opt("osc", "no");
            opt("input-default-bindings", "no");
            opt("input-vo-keyboard", "no");
            {  // the compiled picture shaders are kept between runs: compiling them on the first frames of a channel (more at 4K)
               // makes the start jitter
                std::error_code ec;
                std::string dir = app_dir() + "/shaders";
                std::filesystem::create_directories(dir, ec);
                if (!ec) {
                    opt("gpu-shader-cache", "yes");
                    opt("gpu-shader-cache-dir", dir);
                }
            }
            if (on_path("yt-dlp") || on_path("youtube-dl")) {
                opt("ytdl", "yes");
                opt("ytdl-format", "bestvideo[height<=1080]+bestaudio/best");
            }  // for a trailer on YouTube
            else
                opt("ytdl", "no");  // no downloader installed: mpv's helper script would only add "youtube-dl failed" lines to a
                                    // failed address
        } else {
            opt("vo", "gpu");
            opt("hwdec", "auto-safe");
            opt("fullscreen", "yes");
            opt("idle", "yes");
            opt("force-window", "no");
            opt("osc", "yes");
            opt("input-default-bindings", "yes");
            opt("input-vo-keyboard", "yes");
        }
        mpv_request_log_messages(m, std::getenv("ARMCHAIR_MPV_LOG")
                                        ? std::getenv("ARMCHAIR_MPV_LOG")
                                        : "info");  // ARMCHAIR_MPV_LOG=v shows why a decoder was not used // mpv's own messages,
                                                    // so a stream that won't open says why
        if (mpv_initialize(m) < 0) {
            mpv_terminate_destroy(m);
            throw std::runtime_error("mpv_initialize failed");
        }
        return m;
    }
    void bind(mpv_handle* m, const std::string& key, const std::string& cmd) {
        command_rc(m, {"keybind", key, cmd});
    }  // a key name this mpv lacks is harmless

    // The fonts folder next to the program (Windows and AppImage), the installed copy, or the source folder; "" if none.
    static std::string bundled_fonts_dir() {
        std::filesystem::path here = QCoreApplication::applicationDirPath().toStdString();
        std::vector<std::filesystem::path> tries = {here / "fonts", here / ".." / "share" / "armchairiptv" / "fonts",
                                                    here / ".." / "fonts"};
#ifdef ARMCHAIR_QML_DIR
        tries.push_back(std::filesystem::path(ARMCHAIR_QML_DIR) / ".." / "fonts");
#endif
        std::error_code ec;
        for (const auto& t : tries)
            if (std::filesystem::exists(t / "OpenSans-Regular.ttf", ec)) return std::filesystem::weakly_canonical(t, ec).string();
        return {};
    }

    void configure(mpv_handle* m) {
        std::vector<std::pair<std::string, std::string>> opts = live_opts();
        auto put = [&](const std::string& k, const std::string& v) {
            for (auto& kv : opts)
                if (kv.first == k) {
                    kv.second = v;
                    return;
                }
            opts.push_back({k, v});
        };
        if (embedded)
            for (auto& kv : embed_opts()) put(kv.first, kv.second);
        if (!ua_.empty()) put("user-agent", ua_);
        for (auto& kv : extra_) put(kv.first, kv.second);
        // The subtitle font (Open Sans) travels with the program, so subtitles look the same on every computer.
        if (std::string fd = bundled_fonts_dir(); !fd.empty()) put("sub-fonts-dir", fd);
        // ARMCHAIR_MPV="tone-mapping=clip,deband=no": extra mpv options, for trying things out without editing code.
        std::string env = std::getenv("ARMCHAIR_MPV") ? std::getenv("ARMCHAIR_MPV") : "";
        if (embedded && hwdec().rfind("vaapi", 0) == 0 && env.find("vaapi-device") == std::string::npos)
            put("vaapi-device", VAAPI_DEVICE);
        for (size_t a = 0; a <= env.size();) {
            size_t b = env.find(',', a);
            if (b == std::string::npos) b = env.size();
            std::string pair = env.substr(a, b - a);
            size_t eq = pair.find('=');
            if (eq != std::string::npos) put(py_strip(pair.substr(0, eq)), py_strip(pair.substr(eq + 1)));
            a = b + 1;
        }
        for (auto& kv : opts) set_prop(m, kv.first, kv.second, "mpv option " + kv.first + "=" + kv.second + " refused");
        if (embedded) {
            observe(m);
            return;
        }  // keys arrive through the window, not mpv
        std::string up = up_is_next ? "next" : "prev", down = up_is_next ? "prev" : "next";
        for (const char* k : {"UP", "CHANNEL_UP", "PGUP"}) bind(m, k, "script-message armchair " + up);
        for (const char* k : {"DOWN", "CHANNEL_DOWN", "PGDWN"}) bind(m, k, "script-message armchair " + down);
        bind(m, "NEXT", "script-message armchair next");
        bind(m, "PREV", "script-message armchair prev");
        for (auto [action, keys] : std::vector<std::pair<std::string, std::vector<std::string>>>{
                 {"last", {"l", "TAB"}}, {"fav", {"f"}}, {"info", {"i"}}, {"enter", {"ENTER", "KP_ENTER"}}})
            for (auto& k : keys) bind(m, k, "script-message armchair " + action);
        for (char d : std::string("0123456789")) {
            bind(m, std::string(1, d), std::string("script-message armchair digit-") + d);
            bind(m, std::string("KP") + d, std::string("script-message armchair digit-") + d);
        }
        for (const char* k : {"ESC", "BS", "q", "STOP"}) bind(m, k, "stop");
        mpv_observe_property(m, 0, "idle-active", MPV_FORMAT_FLAG);
        mpv_observe_property(m, 1, "audio-params", MPV_FORMAT_NODE);
    }
    // Embedded: the events and properties the controls show.
    void observe(mpv_handle* m) {
        mpv_observe_property(m, 0, "idle-active", MPV_FORMAT_FLAG);
        for (size_t i = 0; i < OBSERVED.size(); i++) {
            const std::string& n = OBSERVED[i];
            mpv_format f = n == "pause"                                                   ? MPV_FORMAT_FLAG
                           : (n == "time-pos" || n == "duration" || n == "container-fps") ? MPV_FORMAT_DOUBLE
                           : n == "hwdec-current"                                         ? MPV_FORMAT_STRING
                                                                                          : MPV_FORMAT_NODE;
            mpv_observe_property(m, 100 + i, n.c_str(), f);
        }
    }

    mpv_handle* ensure() {
        mpv_handle* m;
        {
            std::lock_guard<std::mutex> g(lock_);
            if (mpv_) return mpv_;
            if (closed_ && embedded) events_.join();  // its renderer still holds it
            if (closed_ && !embedded) terminate(closed_);
            closed_ = nullptr;
            m = make();
            try {
                configure(m);
            } catch (...) {
                mpv_terminate_destroy(m);
                throw;
            }
            mpv_ = m;
            stop_events_ = false;
            events_ = std::thread([this, m] { run_events(m); });
        }
        if (!embedded) {
            {
                std::lock_guard<std::mutex> g(af_lock_);
                af_known_ = false;
            }
            apply_af();
        }
        return m;
    }
    // The event thread reads from m, so it ends first. m is no longer in mpv_ or closed_ here.
    void terminate(mpv_handle* m) {
        stop_events_ = true;
        mpv_wakeup(m);
        if (events_.joinable()) events_.join();
        mpv_terminate_destroy(m);
    }
    void discard(mpv_handle* m) {
        {
            std::lock_guard<std::mutex> g(lock_);
            if (mpv_ != m && closed_ != m) return;
            mpv_ = closed_ = nullptr;
        }
        terminate(m);
    }

    // -- mpv thread --------------------------------------------------------
    void run_events(mpv_handle* m) {
        while (true) {
            mpv_event* ev = mpv_wait_event(m, -1);
            if (ev->event_id == MPV_EVENT_SHUTDOWN) {
                std::lock_guard<std::mutex> g(
                    lock_);  // the core is gone (its window was closed, say): forget it, but only if it is still the current one
                if (mpv_ == m) {
                    mpv_ = nullptr;
                    closed_ = m;
                }
                return;
            }
            if (stop_events_) return;
            if (ev->event_id == MPV_EVENT_NONE) continue;
            guarded("mpv event", [&] { handle_event(ev); });
        }
    }
    void handle_event(mpv_event* ev) {
        switch (ev->event_id) {
        case MPV_EVENT_CLIENT_MESSAGE: {
            auto* cm = static_cast<mpv_event_client_message*>(ev->data);
            if (cm->num_args >= 2 && std::string(cm->args[0]) == "armchair") message(cm->args[1]);
            break;
        }
        case MPV_EVENT_PLAYBACK_RESTART:
            if (first_.exchange(false)) {
                if (embedded) set_pause(false);  // a new picture never starts paused
                double secs = now_s() - t0_;
                QMetaObject::invokeMethod(this, [this, secs] { emit started(secs); }, Qt::QueuedConnection);
            }
            break;
        case MPV_EVENT_END_FILE: {
            auto* ef = static_cast<mpv_event_end_file*>(ev->data);
            // The end of the file this one replaced arrives after the new one has been asked for: only an error, not that, means
            // it never started.
            if (ef->reason == MPV_END_FILE_REASON_STOP || ef->reason == MPV_END_FILE_REASON_QUIT ||
                ef->reason == MPV_END_FILE_REASON_REDIRECT || ef->reason == MPV_END_FILE_REASON_EOF)
                break;
            std::string err;
            {
                std::lock_guard<std::mutex> g(err_lock_);
                err = last_error_;
            }
            if (first_ && !err.empty()) {
                first_ = false;
                QString why = refused_ ? QString::fromUtf8(REFUSED_TEXT_) : qs(err);
                QMetaObject::invokeMethod(this, [this, why] { emit failed(why); }, Qt::QueuedConnection);
            }
            break;
        }
        case MPV_EVENT_LOG_MESSAGE: {
            auto* lm = static_cast<mpv_event_log_message*>(ev->data);
            on_log(lm->level ? lm->level : "", lm->prefix ? lm->prefix : "", lm->text ? lm->text : "");
            break;
        }
        case MPV_EVENT_PROPERTY_CHANGE: {
            auto* p = static_cast<mpv_event_property*>(ev->data);
            on_property(ev->reply_userdata, p);
            break;
        }
        default: break;
        }
    }
    void message(const std::string& a) {
        auto post = [this](std::function<void()> f) { QMetaObject::invokeMethod(this, std::move(f), Qt::QueuedConnection); };
        if (a == "next")
            post([this] { emit zap(1); });
        else if (a == "prev")
            post([this] { emit zap(-1); });
        else if (a == "last")
            post([this] { emit last(); });
        else if (a == "fav")
            post([this] { emit toggleFav(); });
        else if (a == "info")
            post([this] { emit info(); });
        else if (a == "enter")
            post([this] { emit enter(); });
        else if (a.rfind("digit-", 0) == 0) {
            QString d = qs(a.substr(6));
            post([this, d] { emit digit(d); });
        }
    }
    void on_property(uint64_t id, mpv_event_property* p) {
        std::string name = p->name ? p->name : "";
        if (name == "idle-active") {
            bool v = p->format == MPV_FORMAT_FLAG && *static_cast<int*>(p->data) != 0;
            QMetaObject::invokeMethod(this, [this, v] { emit idle(v); }, Qt::QueuedConnection);
            return;
        }
        if (name == "audio-params" && !embedded) {
            apply_af();
            return;
        }
        if (!embedded || id < 100) return;
        QVariant v;
        if (p->format == MPV_FORMAT_FLAG)
            v = *static_cast<int*>(p->data) != 0;
        else if (p->format == MPV_FORMAT_DOUBLE)
            v = *static_cast<double*>(p->data);
        else if (p->format == MPV_FORMAT_STRING)
            v = qs(*static_cast<char**>(p->data));
        else if (p->format == MPV_FORMAT_NODE)
            v = to_variant(node_to_json(*static_cast<mpv_node*>(p->data)));
        QString n = qs(name);
        QMetaObject::invokeMethod(this, [this, n, v] { emit prop(n, v); }, Qt::QueuedConnection);
        if (name == "audio-params") apply_af();
    }
    // mpv's own messages. The last error is what a failed start shows.
    void on_log(const std::string& level, const std::string& prefix, const std::string& raw) {
        std::string text = py_strip(scrub(raw));
        if (text.empty()) return;
        static const char* HW[] = {"hwdec",   "vaapi",        "va-api",       "libva",         "dmabuf", "egl",
                                   "interop", "hardware dec", "software dec", "video decoder", "vd:",    "gpu-context",
                                   "opengl",  "--vid=",       "--aid=",       "shader"};  // the last two: the track lines, which
                                                                                          // name the video codec
        bool hw = false;
        std::string low = py_lower(prefix + " " + text);
        for (auto* w : HW)
            if (low.find(w) != std::string::npos) hw = true;
        if (low.find(" vo") != std::string::npos || low.rfind("vo ", 0) == 0) hw = true;
        if (level != "fatal" && level != "error" && level != "warn" && !hw) return;  // info is kept only for decoding
        auto starts = [&](std::initializer_list<const char*> l) {
            for (auto* s : l)
                if (text.rfind(s, 0) == 0) return true;
            return false;
        };
        if (starts({"hevc: Could not find ref", "hevc: Error constructing", "h264: Missing reference", "h264: co located"})) {
            double now = now_s();  // a stream joined mid-GOP says this a lot
            if (now - ref_logged_ < 2.0) return;
            ref_logged_ = now;
        }
        if (starts({"h264: non-existing PPS", "h264: no frame", "NULL: non-existing PPS", "Error while decoding frame"})) {
            // A catch-up that begins part way through a picture says this hundreds of times a second until the next full picture;
            // writing each line to the log file is work the screen's thread waits for. One line every two seconds, with a count.
            double now = now_s();
            ref_skipped_++;
            if (now - ref_logged_ < 2.0) return;
            ref_logged_ = now;
            text += " (" + std::to_string(ref_skipped_) + " lines like this since the last one shown)";
            ref_skipped_ = 0;
        }
        if (text.rfind("Audio device underrun", 0) == 0) {
            double now = now_s();  // said many times a second: count, say once
            underruns++;
            underrun_at = now;
            if (now - underrun_logged_ < 5.0) return;
            underrun_logged_ = now;
            text += " (" + std::to_string(underruns.load()) + " so far on this channel)";
        }
        log_line("mpv " + level + " " + prefix + ": " + text);
        if (text.find("not a valid input name") != std::string::npos) return;  // a key this mpv lacks: harmless
        if (starts({"h264: non-existing PPS", "h264: no frame", "NULL: non-existing PPS"}))
            return;  // a stream joined part way in says this until the next full picture
        if (level == "fatal" || level == "error") {
            {
                std::lock_guard<std::mutex> g(err_lock_);
                last_error_ = prefix + ": " + text;
            }
            if (text.find("HTTP error 460") != std::string::npos || text.find("HTTP error 429") != std::string::npos ||
                low.find("http error 460") != std::string::npos || low.find("http error 429") != std::string::npos)
                refused_ = true;
        }
    }
};

}  // namespace arm
