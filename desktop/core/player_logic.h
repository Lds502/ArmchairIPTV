// The small pure helpers around the player in armchair.py: stream labels, the info rows, badges, recording names, which player to
// use, the decoder to ask mpv for, external players. Everything the machine decides (files, environment, installed programs) is
// passed in.
#pragma once
#include <cmath>
#include <ctime>
#include <functional>
#include "catalog_logic.h"

namespace arm {

inline std::string fmt_printf(const char* f, double v) {
    char b[400];
    std::snprintf(b, sizeof b, f, v);
    return b;
}
// Python's format(x, "g") for a number
inline std::string fmt_g(double v) {
    return fmt_printf("%g", v);
}

// One line for a stream in mpv's track list: "English - AC3 5.1".
inline std::string track_label(const Json& t, int n) {
    std::vector<std::string> parts;
    std::string lang = py_strip(py_str(or_(t.get("lang"), Json(""))));
    std::string title = py_strip(py_str(or_(t.get("title"), Json(""))));
    if (!lang.empty()) parts.push_back(upper_ascii(lang));
    if (!title.empty() && py_lower(title) != py_lower(lang)) parts.push_back(title);
    std::vector<std::string> detail;
    std::string type = t.get("type").is_string() ? t.get("type").str() : "";
    if (t.get("codec").truthy()) detail.push_back(upper_ascii(py_str(t.get("codec"))));
    if (type == "audio" && t.get("demux-channel-count").truthy()) detail.push_back(py_str(t.get("demux-channel-count")) + "ch");
    if (type == "video" && t.get("demux-w").truthy() && t.get("demux-h").truthy())
        detail.push_back(py_str(t.get("demux-w")) + "x" + py_str(t.get("demux-h")));
    std::string label;
    for (size_t i = 0; i < parts.size(); i++) label += (i ? " - " : "") + parts[i];
    if (label.empty()) label = "Track " + std::to_string(n);
    if (!detail.empty()) {
        label += "  (";
        for (size_t i = 0; i < detail.size(); i++) label += (i ? " " : "") + detail[i];
        label += ")";
    }
    return label;
}

// A safe file name for a recording of `title`.
inline std::string record_name(const std::string& title, double when) {
    std::string base;
    bool dash = false;
    for (unsigned char c : title) {
        if (std::isalnum(c) && c < 0x80) {
            if (dash && !base.empty()) base += '-';
            dash = false;
            base += static_cast<char>(c);
        } else
            dash = true;
    }
    // the strip of "-" at both ends is done above (a leading separator is skipped, a trailing one never written); the cut to 60
    // comes after it
    if (base.size() > 60) base.resize(60);
    time_t t = static_cast<time_t>(when != 0 ? when : static_cast<double>(std::time(nullptr)));
    std::tm tm{};
    localtime_r(&t, &tm);
    char b[32];
    std::strftime(b, sizeof b, "%Y%m%d-%H%M%S", &tm);
    return (base.empty() ? "recording" : base) + "-" + b + ".ts";
}

// The little chips on the player ("HD", "25 FPS", "STEREO") from what mpv reports about the picture and the sound.
inline std::vector<std::string> make_badges(const Json& video, const Json& fps, const Json& audio, const std::string& hw = "") {
    std::vector<std::string> out;
    Json v = or_(video, Json::object()), a = or_(audio, Json::object());
    if (!v.is_object() || !a.is_object()) throw std::runtime_error("AttributeError");
    auto h = py_int(or_(v.get("h"), Json(0)));
    if (h && *h) out.push_back(*h >= 2000 ? "4K" : *h >= 700 ? "HD" : "SD");
    if (fps.truthy()) {
        auto f = py_float(fps);
        if (f && *f > 1) out.push_back(std::to_string(static_cast<long long>(std::nearbyint(*f))) + " FPS");
    }
    std::string ch = py_str(or_(a.get("channels"), Json("")));
    if (!ch.empty()) out.push_back(upper_ascii(ch.substr(0, ch.find('('))));
    if (!hw.empty() && hw != "no") out.push_back("HW");  // the graphics chip is decoding
    return out;
}

// {"embed" | "window", why}: embedded video is the default when it can be had; a start that crashed while drawing it (marker left
// behind) falls back to the separate mpv window until --player embed asks again.
inline std::pair<std::string, std::string> choose_player(const std::string& mode, bool available, bool marker_exists) {
    if (mode == "window") return {"window", ""};
    if (!available) return {"window", "embedded video needs the render API of libmpv and Qt's OpenGL scene graph"};
    if (mode == "auto" && marker_exists)
        return {"window", "the embedded player failed last time (--player embed tries it again)"};
    return {"embed", ""};
}

inline std::string rate_text(const Json& bits) {
    auto v = py_float(bits);
    if (!v || *v <= 0) return "";
    return *v >= 1e6 ? fmt_printf("%.1f", *v / 1e6) + " Mb/s" : fmt_printf("%.0f", *v / 1e3) + " kb/s";
}
// A measured picture rate as the standard rate it is (23.9 is 23.976), or as it is when it is none of them.
inline double snap_fps(double r) {
    static const double rates[] = {23.976, 24, 25, 29.97, 30, 50, 59.94, 60};
    double near_ = rates[0];
    for (double x : rates)
        if (std::fabs(x - r) < std::fabs(near_ - r)) near_ = x;
    if (std::fabs(near_ - r) < 0.06 * near_) return near_;
    return std::strtod(fmt_printf("%.1f", r).c_str(), nullptr);
}

// The stream-info tab of the player menu, from mpv's properties. A line is left out when mpv doesn't know that part yet.
inline std::vector<Json> stream_info_rows(const Json& p) {
    Json v = or_(p.get("video_params"), Json::object()), a = or_(p.get("audio_params"), Json::object());
    std::vector<std::pair<std::string, std::string>> out;
    Json w = v.get("w"), h = v.get("h");
    if (w.truthy() && h.truthy()) {
        std::string extra = v.get("pixelformat").truthy() ? py_str(v.get("pixelformat")) : "";
        out.push_back({"Picture", py_str(w) + " \xC3\x97 " + py_str(h) + (extra.empty() ? "" : "   " + extra)});
    }
    Json codec = or_(p.get("video_codec"), p.get("video_format"));
    if (codec.truthy()) {
        std::string s = py_str(codec);
        out.push_back({"Video", s.substr(0, s.find(" / "))});
    }
    Json fps = or_(p.get("container_fps"), Json(0));
    Json shown = or_(or_(p.get("estimated_vf_fps"), p.get("measured_fps")), Json(0));
    if (fps.truthy())
        out.push_back(
            {"Frame rate", fmt_g(py_float(fps).value_or(0)) + " fps" +
                               (shown.truthy() ? "   (showing " + fmt_printf("%.1f", py_float(shown).value_or(0)) + ")" : "")});
    else if (shown.truthy() && py_float(shown).value_or(0) > 10)
        out.push_back({"Frame rate", fmt_g(snap_fps(py_float(shown).value())) + " fps   (measured)"});
    else if (p.get("video_params").truthy())
        out.push_back({"Frame rate", "measuring\xE2\x80\xA6"});
    if (!rate_text(p.get("video_bitrate")).empty()) out.push_back({"Video bitrate", rate_text(p.get("video_bitrate"))});
    Json ac = p.get("audio_codec_name");
    if (ac.truthy()) {
        std::vector<std::string> bits{py_str(ac)};
        Json ch = or_(a.get("hr-channels"), a.get("channels"));
        if (ch.truthy()) bits.push_back(py_str(ch));
        if (a.get("samplerate").truthy())
            bits.push_back(fmt_g(static_cast<double>(py_int(a.get("samplerate")).value()) / 1000) + " kHz");
        std::string s;
        for (size_t i = 0; i < bits.size(); i++) s += (i ? "  \xC2\xB7  " : "") + bits[i];
        out.push_back({"Audio", s});
    }
    if (!rate_text(p.get("audio_bitrate")).empty()) out.push_back({"Audio bitrate", rate_text(p.get("audio_bitrate"))});
    Json hw = p.get("hwdec_current"), wanted = p.get("hwdec_wanted");
    if (hw.truthy() && !py_eq(hw, Json("no")))
        out.push_back({"Decoder", py_str(hw) + " (hardware)"});
    else if (wanted.truthy() && !py_eq(wanted, Json("no")))
        out.push_back({"Decoder", "software (hardware was asked for: " + py_str(wanted) + ")"});
    else
        out.push_back({"Decoder", "software"});
    auto num = [&](const char* k) { return py_float(or_(p.get(k), Json(0))).value_or(0); };
    out.push_back(
        {"Dropped frames", std::to_string(static_cast<long long>(num("frame_drop_count") + num("decoder_frame_drop_count")))});
    if (!p.get("demuxer_cache_duration").is_null())
        out.push_back({"Buffered", fmt_printf("%.0f", py_float(p.get("demuxer_cache_duration")).value()) + " s"});
    if (p.get("file_format").truthy()) out.push_back({"Container", py_str(p.get("file_format"))});
    std::vector<Json> rows;
    for (size_t i = 0; i < out.size(); i++) {
        Json r = Json::object();
        r.set("id", Json(-1 - static_cast<int>(i)));
        r.set("on", false);
        r.set("label", Json(out[i].first + ":   " + out[i].second));
        rows.push_back(r);
    }
    return rows;
}

// [{"id", "label", "on"}] of the streams of one kind; subtitles start with "Off".
inline std::vector<Json> track_options(const Json& track_list, const std::string& kind) {
    std::vector<Json> rows;
    int n = 0;
    if (track_list.is_array()) {
        for (const auto& t : track_list.items()) {
            if (t.is_object() && t.get("type").is_string() && t.get("type").str() == kind) {
                n++;
                Json r = Json::object();
                r.set("id", Json(static_cast<int64_t>(py_int(or_(t.get("id"), Json(0))).value())));
                r.set("label", Json(track_label(t, n)));
                r.set("on", Json(t.get("selected").truthy()));
                rows.push_back(r);
            }
        }
    }
    if (kind == "sub") {
        bool any = false;
        for (auto& r : rows)
            if (r.get("on").truthy()) any = true;
        Json off = Json::object();
        off.set("id", Json(0));
        off.set("label", Json("Off"));
        off.set("on", Json(!any));
        rows.insert(rows.begin(), off);
    }
    return rows;
}

struct Machine {                      // what default_hwdec needs to know
    const char* env_hwdec = nullptr;  // ARMCHAIR_HWDEC
    bool is_windows = false, nvidia_driver = false, vaapi_device = false;
};
// The mpv hwdec value for a Settings choice. "Hardware" ("vaapi", also the old "auto" and "nvdec") keeps each frame on the
// graphics chip and "Hardware (copy)" ("vaapi-copy", also "nvdec-copy") copies it back to memory; which API does it is this
// computer's business: Nvidia's NVDEC where its driver is, otherwise VA-API (AMD, Intel), Direct3D 11 on Windows. With no
// hardware to use, Hardware means software.
inline std::string default_hwdec(const std::string& choice, const Machine& m) {
    if (m.env_hwdec) return m.env_hwdec;
    if (choice == "no") return "no";
    bool copy = choice == "vaapi-copy" || choice == "nvdec-copy";
    // Windows: mpv picks (auto-safe). With the MSYS2 build of mpv that is Direct3D 11 with a copy: its NVDEC does not work with
    // the OpenGL drawing (tried: it fell to software), so there is no copy-free route in this build.
    if (m.is_windows) return copy ? "d3d11va-copy" : "auto-safe";
    if (m.nvidia_driver) return copy ? "nvdec-copy" : "nvdec,nvdec-copy";
    if (!m.vaapi_device) return "no";
    return copy ? "vaapi-copy" : "vaapi";
}

struct ExternalPlayer {
    std::string name;
    std::vector<std::string> cmd;
};
inline std::vector<ExternalPlayer> external_players(const std::function<bool(const std::string&)>& which,
                                                    const std::function<bool(const std::string&)>& flatpak_has) {
    static const std::vector<ExternalPlayer> ALL = {
        {"VLC", {"vlc"}},           {"VLC (Flatpak)", {"flatpak", "run", "org.videolan.VLC"}},
        {"mpv", {"mpv", "--fs"}},   {"Celluloid", {"celluloid"}},
        {"SMPlayer", {"smplayer"}}, {"Kodi", {"kodi"}}};
    std::vector<ExternalPlayer> out;
    for (const auto& p : ALL) {
        if (p.cmd[0] == "flatpak") {
            if (which("flatpak") && flatpak_has(p.cmd.back())) out.push_back(p);
        } else if (which(p.cmd[0]))
            out.push_back(p);
    }
    return out;
}

}  // namespace arm
