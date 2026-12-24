// mpv drawn inside the QML scene (mpvitem.py): libmpv's OpenGL render API on a QQuickFramebufferObject, so a channel plays in the
// preview window and the same picture grows to full screen. Written against Qt 6 and libmpv 2; NOT COMPILED OR TESTED YET. A
// failure is logged and reported through `failed`; the crash marker (see EMBED_MARK in the Python app) makes the next start fall
// back to the separate mpv window by itself.
#pragma once
#include <QByteArray>
#include <QGuiApplication>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions>
#include <QQuickFramebufferObject>
#include <QQuickOpenGLUtils>
#include <QQuickWindow>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <functional>
#include "../core/applog.h"
#include <mpv/client.h>
#include <mpv/render_gl.h>
#ifndef _WIN32
#include <dlfcn.h>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace arm {

struct MpvVideoState {
    std::function<mpv_handle*()> core;  // the player's mpv handle (null until mpv exists)
    std::function<void(const std::string&)> log;
    std::string marker;  // written while the first frames are drawn; removed once they are
    static constexpr int FRAMES_OK = 5;
    std::atomic<bool> drew{false}, context_made{false};
    std::atomic<long long> rendered{0}, asked{0};
    std::atomic<double> render_secs{0}, wait_secs{0}, gpu_secs{0};
    std::atomic<int> width{0}, height{0};
    // Waiting for the graphics chip after every picture (to time it) holds the render thread up, so it is done in debug mode only
    // (ARMCHAIR_FINISH=0 turns it off there too)
    bool finish_env = std::getenv("ARMCHAIR_FINISH") == nullptr || std::string(std::getenv("ARMCHAIR_FINISH")) != "0";
    bool want_finish() const { return finish_env && diagnostics(); }
    bool flip_y = std::getenv("ARMCHAIR_FLIP") != nullptr && std::string(std::getenv("ARMCHAIR_FLIP")) != "0";
    std::atomic<double> last_ask{0};  // when mpv last said "a picture is ready" (steady clock seconds); 0: none pending
    void say(const std::string& m) const {
        if (log) log(m);
    }
    void mark(bool on) const {
        if (marker.empty()) return;
        std::error_code ec;
        if (on) {
            std::filesystem::create_directories(std::filesystem::path(marker).parent_path(), ec);
            std::ofstream(marker) << "drawing\n";
        } else
            std::filesystem::remove(marker, ec);
    }
};
inline MpvVideoState& mpv_video_state() {
    static MpvVideoState s;
    return s;
}
inline double steady_secs() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

class MpvVideo : public QQuickFramebufferObject {
    Q_OBJECT
    Q_PROPERTY(bool hold READ hold WRITE setHold NOTIFY
                   holdChanged)  // while true the picture is not redrawn: a menu sliding over it has the GPU to itself
public:
    explicit MpvVideo(QQuickItem* parent = nullptr) : QQuickFramebufferObject(parent) {
        connect(this, &MpvVideo::frameWanted, this, &QQuickItem::update,
                Qt::QueuedConnection);  // from mpv's thread: draw again, on the GUI thread
    }
    bool hold() const { return hold_; }
    void setHold(bool v) {
        if (v == hold_) return;
        hold_ = v;
        emit holdChanged();
        if (!v) update();
    }
    Renderer* createRenderer() const override;
signals:
    void frameWanted();
    void failed(const QString& why);
    void holdChanged();

private:
    friend class MpvRenderer;
    bool hold_ = false;
};

class MpvRenderer : public QQuickFramebufferObject::Renderer {
public:
    explicit MpvRenderer(MpvVideo* item) : item_(item) {}
    ~MpvRenderer() override {
        if (ctx_) mpv_render_context_free(ctx_);
    }

    QOpenGLFramebufferObject* createFramebufferObject(const QSize& size) override {
        QOpenGLFramebufferObjectFormat fmt;
        fmt.setAttachment(QOpenGLFramebufferObject::NoAttachment);
        return new QOpenGLFramebufferObject(size, fmt);
    }
    void synchronize(QQuickFramebufferObject* it) override {
        auto* v = static_cast<MpvVideo*>(it);
        hold_ = v->hold_;
        window_ = v->window();
        size_ = QSize(static_cast<int>(v->width()), static_cast<int>(v->height()));
    }
    void render() override {
        auto& S = mpv_video_state();
        if (dead_) return;
        try {
            mpv_handle* core = S.core ? S.core() : nullptr;
            if (!core) {
                if (!warned_) {
                    warned_ = true;
                    S.say("embedded player: render asked, no mpv yet");
                }
                return;
            }
            if (!ctx_) create(core);
            if (hold_ && frames_ > 0) return;  // menus sliding: keep the last picture, draw nothing new
            QOpenGLFramebufferObject* fbo = framebufferObject();
            int w = fbo ? fbo->width() : 0, h = fbo ? fbo->height() : 0;
            if (w <= 0 || h <= 0) {
                w = std::max(1, size_.width());
                h = std::max(1, size_.height());
            }
            unsigned fb = fbo ? fbo->handle() : 0;
            if (frames_ < 5 || (frames_ % 300 == 0 && diagnostics()))
                S.say("embedded player: frame " + std::to_string(frames_) + " fbo=" + std::to_string(fb) +
                      " size=" + std::to_string(w) + "x" + std::to_string(h));
            double t0 = steady_secs();
            // libmpv's contract: after "a picture is ready", call update() on the render thread, then draw
            mpv_render_context_update(ctx_);
            mpv_opengl_fbo f{static_cast<int>(fb), w, h, 0};
            int flip = S.flip_y ? 1 : 0,
                block = 0;  // do not wait for the video's frame time: Qt's render thread already waits for the refresh
            mpv_render_param params[] = {{MPV_RENDER_PARAM_OPENGL_FBO, &f},
                                         {MPV_RENDER_PARAM_FLIP_Y, &flip},
                                         {MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME, &block},
                                         {MPV_RENDER_PARAM_INVALID, nullptr}};
            int rc = mpv_render_context_render(ctx_, params);
            if (rc < 0) throw std::runtime_error(std::string("mpv_render_context_render returned ") + std::to_string(rc));
            if (S.last_ask > 0) {
                S.wait_secs = S.wait_secs + (t0 - S.last_ask);
                S.last_ask = 0;
            }
            S.width = w;
            S.height = h;
            S.rendered++;
            S.render_secs = S.render_secs + (steady_secs() - t0);
            if (S.want_finish()) finish(t0);        // also times the graphics chip
            QQuickOpenGLUtils::resetOpenGLState();  // hand the GL state back to Qt
            frames_++;
            S.drew = true;
            if (frames_ == MpvVideoState::FRAMES_OK) {
                S.mark(false);
                S.say("embedded player: drawing");
            }
        } catch (const std::exception& e) {
            dead_ = true;
            S.say(std::string("embedded player failed:\n") + e.what());
            QMetaObject::invokeMethod(
                item_, [it = item_] { emit it->failed(QStringLiteral("The embedded video could not start.")); },
                Qt::QueuedConnection);
        }
    }

private:
    MpvVideo* item_;
    mpv_render_context* ctx_ = nullptr;
    QQuickWindow* window_ = nullptr;
    QSize size_{1, 1};
    bool hold_ = false, dead_ = false, warned_ = false;
    int frames_ = 0;

    static void* get_proc(void*, const char* name) {
        QOpenGLContext* gl = QOpenGLContext::currentContext();
        return gl ? reinterpret_cast<void*>(gl->getProcAddress(name)) : nullptr;
    }
    static void wanted(void* self) {
        auto& S = mpv_video_state();
        S.asked++;
        if (S.last_ask == 0) S.last_ask = steady_secs();
        auto* r = static_cast<MpvRenderer*>(self);
        QMetaObject::invokeMethod(r->item_, &MpvVideo::frameWanted, Qt::QueuedConnection);
    }
    void finish(double t0) {
        QOpenGLContext* gl = QOpenGLContext::currentContext();
        if (!gl) return;
        gl->functions()->glFinish();
        auto& S = mpv_video_state();
        S.gpu_secs = S.gpu_secs + (steady_secs() - t0);
    }
    // For zero-copy hardware decoding mpv wants the screen connection Qt draws on (ARMCHAIR_RENDER_DISPLAY: auto, off, wayland,
    // x11).
    void create(mpv_handle* core) {
        auto& S = mpv_video_state();
        QOpenGLContext* gl = QOpenGLContext::currentContext();
        if (gl) {
            const char* r = reinterpret_cast<const char*>(gl->functions()->glGetString(0x1F01));
            const char* v = reinterpret_cast<const char*>(gl->functions()->glGetString(0x1F02));
            S.say(std::string("embedded player: OpenGL renderer ") + (r ? r : "?") + ", " + (v ? v : "?"));
        }
        S.context_made = true;
        S.mark(true);
        std::string want = std::getenv("ARMCHAIR_RENDER_DISPLAY") ? std::getenv("ARMCHAIR_RENDER_DISPLAY") : "auto";
        for (auto& c : want) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        std::string plat = QGuiApplication::platformName().toStdString();
        S.say("embedded player: Qt platform " + plat + ", native display request " + want);
        void* wl = nullptr;
        void* x11 = nullptr;
#ifndef _WIN32
        if (want == "auto") want = plat.rfind("wayland", 0) == 0 ? "wayland" : "x11";
        if (want == "wayland") {
            if (void* lib = dlopen("libwayland-client.so.0", RTLD_LAZY)) {
                auto conn = reinterpret_cast<void* (*)(const char*)>(dlsym(lib, "wl_display_connect"));
                if (conn) wl = conn(nullptr);
                if (wl) S.say("embedded player: passing a Wayland display to mpv");
            }
        } else if (want == "x11") {
            if (void* lib = dlopen("libX11.so.6", RTLD_LAZY)) {
                auto open = reinterpret_cast<void* (*)(const char*)>(dlsym(lib, "XOpenDisplay"));
                if (open) x11 = open(nullptr);
                if (x11) S.say("embedded player: passing an X11 display to mpv");
            }
        }
#endif
        mpv_opengl_init_params init{get_proc, nullptr};
        const char* api = MPV_RENDER_API_TYPE_OPENGL;
        std::vector<mpv_render_param> params{{MPV_RENDER_PARAM_API_TYPE, const_cast<char*>(api)},
                                             {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &init}};
        if (wl) params.push_back({MPV_RENDER_PARAM_WL_DISPLAY, wl});
        if (x11) params.push_back({MPV_RENDER_PARAM_X11_DISPLAY, x11});
#ifndef _WIN32
        // Hands mpv the graphics chip's render device, so hardware decoding can open it with no X11 or Wayland display of its own
        // (the Ubuntu 22.04 build of mpv has no Wayland support). Switch it off with ARMCHAIR_NO_DRM_DISPLAY=1.
        mpv_opengl_drm_params_v2 drm_params{};
        if (!std::getenv("ARMCHAIR_NO_DRM_DISPLAY") && std::filesystem::exists("/dev/dri/renderD128")) {
            static int render_fd = ::open("/dev/dri/renderD128", O_RDWR | O_CLOEXEC);
            if (render_fd >= 0) {
                drm_params.fd = -1;
                drm_params.crtc_id = -1;
                drm_params.connector_id = -1;
                drm_params.atomic_request_ptr = nullptr;
                drm_params.render_fd = render_fd;
                params.push_back({MPV_RENDER_PARAM_DRM_DISPLAY_V2, &drm_params});
                S.say("embedded player: passing the render device to mpv for hardware decoding");
            }
        }
#endif
        params.push_back({MPV_RENDER_PARAM_INVALID, nullptr});
        int rc = mpv_render_context_create(&ctx_, core, params.data());
        if (rc < 0) throw std::runtime_error(std::string("mpv_render_context_create returned ") + std::to_string(rc));
        mpv_render_context_set_update_callback(ctx_, &MpvRenderer::wanted, this);
        S.say("embedded player: render context created");
    }
};

inline QQuickFramebufferObject::Renderer* MpvVideo::createRenderer() const {
    return new MpvRenderer(const_cast<MpvVideo*>(this));
}

}  // namespace arm
