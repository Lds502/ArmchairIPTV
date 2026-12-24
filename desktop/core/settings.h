// Where the stores keep their text: a key and a string value, like QSettings holds them.
// The program uses QSettings (so the files the Python version wrote are read as they are); tests use MemorySettings.
#pragma once
#include <map>
#include <string>
#include <vector>

namespace arm {

class Settings {
public:
    virtual ~Settings() = default;
    virtual std::string get(const std::string& key, const std::string& fallback = "") const = 0;
    virtual void set(const std::string& key, const std::string& value) = 0;
    virtual void remove(const std::string& key) = 0;
    virtual std::vector<std::string> keys() const = 0;
    virtual void sync() {}  // write what is held to disk now (QSettings)
};

class MemorySettings : public Settings {
public:
    std::string get(const std::string& key, const std::string& fallback = "") const override {
        auto it = m_.find(key);
        return it == m_.end() ? fallback : it->second;
    }
    void set(const std::string& key, const std::string& value) override { m_[key] = value; }
    void remove(const std::string& key) override { m_.erase(key); }
    std::vector<std::string> keys() const override {
        std::vector<std::string> out;
        for (const auto& kv : m_) out.push_back(kv.first);
        return out;
    }
    std::map<std::string, std::string> m_;
};

}  // namespace arm
