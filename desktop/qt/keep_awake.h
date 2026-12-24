// Keeps the screen from going blank, and the computer from dozing off, while the app is open (keepawake.py).
// The desktop is asked over the session bus to hold off (what a video player does): org.freedesktop.ScreenSaver, which KDE and
// GNOME answer, and org.freedesktop.PowerManagement for the power settings. Where neither answers, systemd-inhibit holds an idle
// lock instead. NOT COMPILED OR TESTED YET: it needs Qt 6 (DBus) and is built with the application. On Windows the system is told
// with SetThreadExecutionState (the call a video player makes), from the window's own thread.
#pragma once
#ifdef _WIN32
#include "platform.h"
#else
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QProcess>
#include <QStandardPaths>
#endif
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace arm {

class KeepAwake {
public:
    // `enabled` false (ARMCHAIR_NO_INHIBIT): nothing is ever asked.
    explicit KeepAwake(std::function<void(const std::string&)> log, bool enabled = true)
        : log_(std::move(log)), enabled_(enabled) {}
    ~KeepAwake() { release_all(); }
#ifdef _WIN32
    bool held() const { return held_; }
    void set(bool on) {
        if (!enabled_) return;
        if (on && !held_) {
            held_ = SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED) != 0;
            if (log_) log_(std::string("keep awake: ") + (held_ ? "held" : "nothing answered"));
        } else if (!on && held_) {
            release_all();
            if (log_) log_("keep awake: let go");
        }
    }

private:
    bool held_ = false;
    std::function<void(const std::string&)> log_;
    bool enabled_;
    void release_all() {
        SetThreadExecutionState(ES_CONTINUOUS);
        held_ = false;
    }
};
}  // namespace arm
#else
    bool held() const { return !bus_.empty() || fallback_; }
    // set(true) holds the desktop off; set(false) lets go. Safe to call again with the same value.
    void set(bool on) {
        if (!enabled_) return;
        if (on && !held()) {
            static const struct {
                const char* service;
                const char* path;
                const char* iface;
            } WAYS[] = {{"org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver", "org.freedesktop.ScreenSaver"},
                        {"org.freedesktop.PowerManagement", "/org/freedesktop/PowerManagement/Inhibit",
                         "org.freedesktop.PowerManagement.Inhibit"}};
            for (const auto& w : WAYS) {
                QDBusConnection bus = QDBusConnection::sessionBus();
                if (!bus.isConnected()) break;
                QDBusInterface i(w.service, w.path, w.iface, bus);
                if (!i.isValid()) continue;
                QDBusReply<uint> r = i.call("Inhibit", QString("Armchair"), QString("Watching TV"));
                if (r.isValid()) bus_.push_back({w.service, w.path, w.iface, r.value()});
            }
            if (bus_.empty()) {  // nothing answered: a systemd-inhibit process holds an idle lock for as long as it lives
                const QString exe = QStandardPaths::findExecutable("systemd-inhibit");
                if (!exe.isEmpty()) {
                    auto p = std::make_unique<QProcess>();
                    p->start(exe, {"--what=idle", "--who=Armchair", "--why=Watching TV", "--mode=block", "sleep", "2147483647"});
                    if (p->waitForStarted(2000)) fallback_ = std::move(p);
                }
            }
            if (log_) log_(std::string("keep awake: ") + (held() ? "held" : "nothing answered"));
        } else if (!on && held()) {
            release_all();
            if (log_) log_("keep awake: let go");
        }
    }

private:
    struct Token {
        QString service, path, iface;
        uint cookie;
    };
    std::vector<Token> bus_;
    std::unique_ptr<QProcess> fallback_;
    std::function<void(const std::string&)> log_;
    bool enabled_;
    void release_all() {
        for (const auto& t : bus_) {
            QDBusInterface i(t.service, t.path, t.iface, QDBusConnection::sessionBus());
            if (i.isValid()) i.call("UnInhibit", t.cookie);
        }
        bus_.clear();
        if (fallback_) {
            fallback_->terminate();
            fallback_->waitForFinished(1000);
            fallback_.reset();
        }
    }
};

}  // namespace arm
#endif
