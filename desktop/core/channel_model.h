// The channel grid's and the poster grid's data, without Qt (model.py). qt/models.h puts these behind QAbstractListModel.
// The clock and every "tell the view" call go through members, so the same code runs under a test with a fake clock.
#pragma once
#include <ctime>
#include <functional>
#include <set>
#include <map>
#include <unordered_map>
#include "catalog.h"

namespace arm {

constexpr double HORIZON_S = 12 * 3600;
inline const char* NO_CATCHUP = "No catch-up on this channel";

// Midnight (this computer's time) `offset` days from the day of `now`.
inline double day_start_at(double now, int offset) {
    time_t t = static_cast<time_t>(std::floor(now));
    std::tm tm{};
    localtime_r(&t, &tm);
    tm.tm_mday += offset;
    tm.tm_hour = tm.tm_min = tm.tm_sec = 0;
    tm.tm_isdst = -1;
    return static_cast<double>(mktime(&tm));
}

class ChannelRows {
public:
    // the roles a view asks for
    enum Role { NAME = 0, NUM, ICON, NOW, NEXT, FAV, BLOCKS };
    static constexpr unsigned R_NOW = 1u << NOW, R_NEXT = 1u << NEXT, R_BLOCKS = 1u << BLOCKS, R_FAV = 1u << FAV;

    std::function<double()> clock = [] { return static_cast<double>(std::time(nullptr)); };
    std::function<void(int first, int last, unsigned roles)> changed;  // dataChanged
    std::function<void()> begin_reset, end_reset;
    std::function<void(const Json&)> want_epg, want_week;
    std::function<void(int ms)> arm_flush;  // call flush() after ms
    int batch_ms = 0;
    int day = 0;  // 0 today (the next HORIZON_S), -7..-1 and 1..6 a whole day
    static constexpr int EMPTY_RETRY_S = 600;

    int row_count() const { return static_cast<int>(rows_.size()); }
    const Json* row(int i) const { return i >= 0 && i < row_count() ? &rows_[i] : nullptr; }
    const std::vector<Json>& rows() const { return rows_; }
    const Json* epg(const Json& sid) const {
        auto it = epg_.find(key(sid));
        return it == epg_.end() ? nullptr : &it->second;
    }

    double day_start(int offset) const { return day_start_at(clock(), offset); }

    // [lo, hi) the blocks tile: today from this half hour for HORIZON_S, or a later day from its midnight for 24 h.
    std::pair<double, double> window() const {
        double now = clock();
        if (day == 0) {
            double lo = half_hour(now);
            return {lo, lo + HORIZON_S};
        }
        double lo = day_start_at(now, day);
        return {lo, lo + 86400};
    }
    int archive_days_of(const Json& sid) const {
        const Json* ch = channel(sid);
        return ch ? Catalog::archive_days(*ch) : 0;
    }
    const Json* channel(const Json& sid) const {
        auto it = at_.find(key(sid));
        return it == at_.end() || it->second.empty() ? nullptr : &rows_[it->second.front()];
    }

    // every programme known for a channel: the now/next list and the week
    std::vector<Json> all_progs(const Json& sid) const {
        std::string k = key(sid);
        std::vector<Json> progs;
        auto e = epg_.find(k);
        if (e != epg_.end()) {
            const Json p = e->second.get("progs");
            if (p.is_array())
                for (const auto& x : p.items()) progs.push_back(x);
        }
        auto w = week_.find(k);
        if (w != week_.end()) progs.insert(progs.end(), w->second.begin(), w->second.end());
        return progs;
    }
    const std::vector<Json>& blocks_for(const Json& sid) {
        auto [lo, hi] = window();
        std::string k = key(sid);
        int arch = archive_days_of(sid);
        auto it = bcache_.find(k);
        double want_lo = (day == 0 && arch) ? day_start(0) : lo;
        if (it == bcache_.end() || it->second.first != want_lo) {
            auto e = epg_.find(k);
            std::vector<Json> progs;
            if (e != epg_.end()) {
                const Json p = e->second.get("progs");
                if (p.is_array())
                    for (const auto& x : p.items()) progs.push_back(x);
            }
            auto w = week_.find(k);
            if (w != week_.end()) progs.insert(progs.end(), w->second.begin(), w->second.end());
            if (day == 0 && arch) lo = day_start(0);  // catch-up: the day so far too
            auto blocks = fill_gaps(progs, lo, hi);
            if (!arch) {  // what was shown before cannot be had again on this channel
                double now = clock();
                for (auto& b : blocks)
                    if (b.get("gap").truthy() && b.get("stop").number() <= now) b.set("title", NO_CATCHUP);
            }
            it = bcache_.insert_or_assign(k, std::make_pair(lo, std::move(blocks))).first;
        }
        return it->second.second;
    }
    std::vector<Json> blocks(int i) {
        const Json* c = row(i);
        return c ? blocks_for(c->get("id")) : std::vector<Json>();
    }

    void set_day(int d) {
        d = std::max(-Catalog::ARCHIVE_MAX_DAYS, std::min(6, d));
        if (d == day) return;
        day = d;
        bcache_.clear();
        if (!rows_.empty() && changed) changed(0, row_count() - 1, R_BLOCKS);
    }
    void set_week(const Json& sid, const std::vector<Json>& progs) {
        std::string k = key(sid);
        week_[k] = progs;
        bcache_.erase(k);
        notify(sid, R_BLOCKS);
    }

    // What a view shows in `role` of row i. Asking may ask the caller for the guide (want_epg / want_week).
    Json data(int i, Role role) {
        if (i < 0 || i >= row_count()) return Json();
        const Json c = rows_[i];
        Json sid = c.get("id");
        switch (role) {
        case NAME: return c.get("name");
        case NUM: return c.get("num");
        case ICON: return c.get("icon");
        case FAV: return Json(favs_.count(key(sid)) > 0);
        default: break;
        }
        auto e = epg_.find(key(sid));
        bool miss = e == epg_.end();
        if (miss || e->second.get("until_ts").number() < clock()) {
            if (want_epg) want_epg(sid);
        }  // the first ask, or it ended
        if (role == BLOCKS) {
            std::string k = key(sid);
            if ((day > 0 || archive_days_of(sid)) && !week_.count(k) && !weekreq_.count(k)) {
                weekreq_.insert(k);
                if (want_week) want_week(sid);
            }
            Json out = Json::array();
            for (const auto& b : blocks_for(sid)) out.push(b);
            return out;
        }
        e = epg_.find(key(sid));
        if (e == epg_.end()) return Json("");
        return or_(e->second.get(role == NOW ? "now" : "next"), Json(""));
    }

    void set_rows(std::vector<Json> rows, const std::set<std::string>& favs_keys) {
        if (begin_reset) begin_reset();
        rows_ = std::move(rows);
        at_.clear();
        for (int i = 0; i < row_count(); i++) at_[key(rows_[i].get("id"))].push_back(i);
        favs_ = favs_keys;
        if (end_reset) end_reset();
    }
    static std::string key(const Json& sid) { return sid.dump(); }

    void set_epg(const Json& sid, Json info) {
        if (!info.find("until_ts")) info.set("until_ts", clock() + EMPTY_RETRY_S);
        std::string k = key(sid);
        epg_[k] = info;
        bcache_.erase(k);
        changed_sid(sid);
    }
    void clear_epg() {
        if (begin_reset) begin_reset();
        epg_.clear();
        bcache_.clear();
        week_.clear();
        weekreq_.clear();
        if (end_reset) end_reset();
    }
    void set_fav(const Json& sid, bool on) {
        if (on)
            favs_.insert(key(sid));
        else
            favs_.erase(key(sid));
        notify(sid, R_FAV);
    }
    void flush() {
        flush_armed_ = false;
        std::set<std::string> dirty;
        dirty.swap(dirty_);
        for (const auto& k : dirty) notify_key(k, R_NOW | R_NEXT | R_BLOCKS);
    }

private:
    std::vector<Json> rows_;
    std::unordered_map<std::string, std::vector<int>> at_;
    std::unordered_map<std::string, Json> epg_;
    std::set<std::string> favs_;
    std::unordered_map<std::string, std::pair<double, std::vector<Json>>> bcache_;
    std::unordered_map<std::string, std::vector<Json>> week_;
    std::set<std::string> weekreq_, dirty_;
    bool flush_armed_ = false;

    void notify_key(const std::string& k, unsigned roles) {
        auto it = at_.find(k);
        if (it == at_.end() || !changed) return;
        for (int i : it->second) changed(i, i, roles);
    }
    void notify(const Json& sid, unsigned roles) { notify_key(key(sid), roles); }
    // Guides arrive one channel at a time, hundreds in the first minute: with batch_ms set they are gathered and shown together.
    void changed_sid(const Json& sid) {
        if (batch_ms <= 0) {
            notify(sid, R_NOW | R_NEXT | R_BLOCKS);
            return;
        }
        dirty_.insert(key(sid));
        if (!flush_armed_) {
            flush_armed_ = true;
            if (arm_flush) arm_flush(batch_ms);
        }
    }
};

}  // namespace arm
