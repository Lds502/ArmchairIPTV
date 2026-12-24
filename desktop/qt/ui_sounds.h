// Menu sounds: a soft thock for a move, a choice and Back, played by a program of the system (see core/uisounds.h).
#pragma once
#include <QCoreApplication>
#include <QEvent>
#include <QKeyEvent>
#include <QObject>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include "../core/uisounds.h"
#ifdef _WIN32
#include "../core/platform.h"
// PlaySound from winmm, declared here by hand: mmsystem.h needs the old "far" macro that core/win_undef.h removes
extern "C" __declspec(dllimport) int __stdcall PlaySoundA(const char* sound, void* module, unsigned long flags);
constexpr unsigned long ARM_SND_ASYNC = 0x1, ARM_SND_NODEFAULT = 0x2, ARM_SND_FILENAME = 0x20000;
#endif

namespace arm {

class UiSounds : public QObject {
public:
    UiSounds(std::function<bool()> enabled, std::function<std::string()> volume, std::function<bool()> full,
             std::function<void(const std::string&)> log, QObject* parent = nullptr)
        : QObject(parent), enabled_(std::move(enabled)), volume_(std::move(volume)), full_(std::move(full)),
          log_(std::move(log)) {}
    // false when nothing can be played (the reason is logged)
    bool start(const std::string& folder) {
        paths_ = uisounds::make_all(folder);
        if (paths_.empty()) {
            log_("menu sounds: cannot write the sound files");
            return false;
        }
#ifdef _WIN32
        log_("menu sounds: playing with the Windows sound API");
        QCoreApplication::instance()->installEventFilter(this);
        return true;
#else
        auto cmd = uisounds::find_player();
        if (cmd.empty()) {
            log_("menu sounds: no pw-play, paplay or aplay found");
            return false;
        }
        log_("menu sounds: playing with " + cmd[0]);
        player_ = std::make_unique<uisounds::CommandPlayer>(cmd);
        QCoreApplication::instance()->installEventFilter(this);
        return true;
#endif
    }

protected:
    bool eventFilter(QObject*, QEvent* ev) override {
#ifdef _WIN32
        if (ev->type() != QEvent::KeyPress) return false;
#else
        if (ev->type() != QEvent::KeyPress || !player_) return false;
#endif
        try {
            if (!enabled_() || full_()) return false;
            auto* ke = static_cast<QKeyEvent*>(ev);
            if (uisounds::kind_of(ke->key()).empty()) return false;
            // One key press reaches the window and then the item that has the focus: the same event twice, which must sound once
            // (the 40 ms gate alone is not enough when starting the player takes longer than that).
            // A held key repeats with the time of the first press, so only a first press is checked this way; the gate paces the
            // repeats.
            if (!ke->isAutoRepeat()) {
                if (ke->timestamp() != 0 && ke->timestamp() == last_ts_ && ke->key() == last_key_) return false;
                last_ts_ = ke->timestamp();
                last_key_ = ke->key();
            }
            if (!gate_.ok()) return false;
            auto it = paths_.find(volume_());
            if (it == paths_.end()) it = paths_.find("normal");
#ifdef _WIN32
            // a short file played in the background; a new sound cuts the one still playing, which suits quick key presses
            bool ok = PlaySoundA(it->second.c_str(), nullptr, ARM_SND_FILENAME | ARM_SND_ASYNC | ARM_SND_NODEFAULT) != 0;
#else
            bool ok = player_->play(it->second);
#endif
            if (said_ < 3 || (!ok && said_ < 6)) {
                said_++;
                log_(std::string("menu sounds: played=") + (ok ? "true" : "false") + " volume=" + volume_());
            }
        } catch (const std::exception& e) {
            if (said_ < 6) {
                said_++;
                log_(std::string("menu sounds: error ") + e.what());
            }
        }
        return false;
    }

private:
    std::function<bool()> enabled_;
    std::function<std::string()> volume_;
    std::function<bool()> full_;
    std::function<void(const std::string&)> log_;
    std::map<std::string, std::string> paths_;
#ifndef _WIN32
    std::unique_ptr<uisounds::CommandPlayer> player_;
#endif
    uisounds::Gate gate_;
    int said_ = 0;
    unsigned long last_ts_ = 0;
    int last_key_ = 0;
};

}  // namespace arm
