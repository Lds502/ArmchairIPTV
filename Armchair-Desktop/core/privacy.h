// Clearing what was watched, over a time range (dopeiptv/core/privacy.py).
#pragma once
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>
#include "stores.h"

namespace arm {

inline const std::vector<std::pair<std::string, int>>& privacy_ranges() {
    static const std::vector<std::pair<std::string, int>> r = {
        {"1h", 3600}, {"3h", 3 * 3600}, {"24h", 24 * 3600}, {"5d", 5 * 24 * 3600}, {"all", 0}};
    return r;
}
inline const std::set<std::string> CHANNEL_KINDS = {"live", "catchup"};
inline const std::set<std::string> TITLE_KINDS = {"movie", "episode", "series", "vod", "recording", "local"};

// What a log line may say of what is played: its text, or "<private>" while private viewing is on.
inline std::string for_log(const std::string& text) {
    return private_viewing() ? "<private>" : text;
}

// The moment from which to clear (a Unix time), or nullopt for all.
inline std::optional<double> cutoff(int seconds, std::optional<double> now = std::nullopt) {
    if (seconds <= 0) return std::nullopt;
    double n = now ? *now : static_cast<double>(std::time(nullptr));
    return n - seconds;
}

// Takes out of Recently viewed what was played since `since` (all for nullopt), of `kinds` only when given.
// An entry with no play time goes only when everything is cleared. Returns how many went.
inline int clear_history(HistoryStore& history, std::optional<double> since, const std::set<std::string>* kinds = nullptr) {
    std::vector<Json> keep;
    int gone = 0;
    for (const auto& e : history.items()) {
        Json k = e.get("_kind");
        bool kind_hit = !kinds || (k.is_string() && kinds->count(k.str()));
        std::optional<double> at;
        Json w = e.get("_watched_at");
        if (w.is_string() && !w.str().empty()) at = parse_iso_local(w.str());
        bool time_hit = !since || (at && *at >= *since);
        if (kind_hit && time_hit)
            gone++;
        else
            keep.push_back(e);
    }
    if (gone) {
        history.entries_mut() = keep;
        history.save();
    }
    return gone;
}

inline std::vector<std::string> resume_keys(const Settings& s) {
    std::vector<std::string> out;
    for (const auto& k : s.keys())
        if (k.rfind("resume_positions", 0) == 0) out.push_back(k);
    return out;
}
// Forgets where playback stopped, for every source, since `since` (all for nullopt).
inline int clear_resume(Settings& s, std::optional<double> since) {
    int gone = 0;
    for (const auto& key : resume_keys(s)) {
        Json data = read_json(s, key, Json::object());
        if (!data.is_object()) continue;
        Json keep = Json::object();
        for (const auto& kv : data.members()) {
            if (!kv.second.is_object() || !since) continue;
            Json ts = kv.second.get("ts");
            double t = ts.is_number() ? ts.number() : (ts.is_string() ? std::atof(ts.str().c_str()) : 0.0);
            if (t < *since) keep.set(kv.first, kv.second);
        }
        gone += static_cast<int>(data.size() - keep.size());
        if (keep.size() != data.size()) s.set(key, keep.dump());
    }
    return gone;
}
inline std::vector<std::string> history_keys(const Settings& s) {
    std::vector<std::string> out;
    for (const auto& k : s.keys())
        if (k == "history" || k.rfind("history_", 0) == 0) out.push_back(k);
    return out;
}
// Clears what was watched in the last `seconds` (0: all), for every source; `history` is the active one's store.
inline std::map<std::string, int> clear_recent(Settings& settings, Settings& resume_settings, HistoryStore& history, int seconds,
                                               bool channels = true, bool titles = true, bool positions = true) {
    auto since = cutoff(seconds);
    std::map<std::string, int> out = {{"channels", 0}, {"titles", 0}, {"positions", 0}};
    std::vector<HistoryStore*> stores = {&history};
    std::vector<std::unique_ptr<HistoryStore>> own;
    for (const auto& key : history_keys(settings)) {
        if (key != history.key()) {
            own.push_back(std::make_unique<HistoryStore>(settings, key));
            stores.push_back(own.back().get());
        }
    }
    for (auto* st : stores) {
        if (channels) out["channels"] += clear_history(*st, since, &CHANNEL_KINDS);
        if (titles) out["titles"] += clear_history(*st, since, &TITLE_KINDS);
        if (channels && titles) out["titles"] += clear_history(*st, since, nullptr);
    }
    if (positions) out["positions"] = clear_resume(resume_settings, since);
    return out;
}

}  // namespace arm
