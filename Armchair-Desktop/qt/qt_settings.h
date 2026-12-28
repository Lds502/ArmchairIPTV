// The core's Settings over QSettings (the same file and keys the Python app's QSettings used).
// NOT COMPILED OR TESTED YET: it needs Qt 6 and is built with the application.
#pragma once
#include <QSettings>
#include <QMutex>
#include <QMutexLocker>
#include "../core/settings.h"
#include "qjson.h"

namespace arm {

class QtSettings : public Settings {
public:
    explicit QtSettings(QSettings& s) : s_(s) {}
    std::string get(const std::string& key, const std::string& fallback = "") const override {
        QMutexLocker g(&m_);
        QVariant v = s_.value(qs(key));
        return v.isValid() ? ss(v.toString()) : fallback;
    }
    void set(const std::string& key, const std::string& value) override {
        QMutexLocker g(&m_);
        s_.setValue(qs(key), qs(value));
    }
    void remove(const std::string& key) override {
        QMutexLocker g(&m_);
        s_.remove(qs(key));
    }
    std::vector<std::string> keys() const override {
        QMutexLocker g(&m_);
        std::vector<std::string> out;
        for (const QString& k : s_.allKeys()) out.push_back(ss(k));
        return out;
    }
    void sync() override {
        QMutexLocker g(&m_);
        s_.sync();
    }

private:
    QSettings& s_;
    mutable QMutex m_;
};

}  // namespace arm
