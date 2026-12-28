// The fuller demo (armchairiptv --demo): a made-up provider with channels, a week of guide, films and shows, so the whole app can be
// shown (and photographed for the README) without anybody's account or artwork. The tables come from core/demo_data.h, written by
// tools/make_demo.py, which also draws the pictures in demo/art/. Everything is invented. The pictures are files on this computer,
// named by file:// addresses; playing opens public test streams, so that part needs the internet.
#pragma once
#include <cmath>
#include <cstdio>
#include <ctime>
#include <functional>
#include "clients.h"
#include "demo_data.h"

namespace arm {

class ShowcaseClient : public OfflineClient {
public:
    // art_dir: the folder with the pictures (empty = no pictures). clock: seconds since 1970 (for tests).
    explicit ShowcaseClient(std::string art_dir = "", std::function<double()> clock = nullptr)
        : art_dir_(std::move(art_dir)), clock_(std::move(clock)) {}

    static constexpr int DAYS_BACK = 3, DAYS_AHEAD = 3, EPISODES = 8;

    Json authenticate() override { return account_info(); }
    Json account_info() override {
        Json u = Json::object();
        u.set("username", "demo");
        u.set("status", "Active");
        u.set("exp_date", std::to_string(static_cast<long long>(now() + 200 * 86400.0)));
        u.set("max_connections", "2");
        u.set("active_cons", "0");
        u.set("is_trial", "0");
        Json o = Json::object();
        o.set("user_info", u);
        return o;
    }
    std::string server_address() const override { return "demo"; }

    // ---- live
    Json live_categories() override {
        Json a = Json::array();
        for (const auto& c : demo::LIVE_CATS) a.push(category(c.id, c.name));
        return a;
    }
    Json live_streams(const Json& category) override {
        std::string want = wanted(category);
        Json a = Json::array();
        for (const auto& c : demo::CHANNELS) {
            if (!want.empty() && std::to_string(c.cat) != want) continue;
            Json r = Json::object();
            r.set("num", static_cast<int64_t>(c.id));
            r.set("name", c.name);
            r.set("stream_type", "live");
            r.set("stream_id", static_cast<int64_t>(c.id));
            r.set("stream_icon", art("logo_" + std::to_string(c.id) + ".png"));
            r.set("epg_channel_id", "demo." + std::to_string(c.id));
            r.set("category_id", std::to_string(c.cat));
            r.set("tv_archive", static_cast<int64_t>(1));  // catch-up: three days
            r.set("tv_archive_duration", static_cast<int64_t>(DAYS_BACK));
            a.push(r);
        }
        return a;
    }
    std::string live_url(const Json& id, const std::string&) override { return stream(id, 0); }
    std::vector<std::string> timeshift_urls(const Json& id, const NaiveTime&, long long) override { return {stream(id, 3)}; }

    // The programmes of one channel from `from` to `to`: whole days, back to back, from the channel's own pool of programmes.
    struct Slot {
        double start, stop;
        const demo::Prog* prog;
    };
    std::vector<Slot> schedule(int channel, double from, double to) const {
        std::vector<Slot> out;
        if (channel < 1 || channel > static_cast<int>(sizeof(demo::CHANNELS) / sizeof(demo::CHANNELS[0]))) return out;
        const auto& c = demo::CHANNELS[channel - 1];
        int n = 0;
        const demo::Prog* pool = demo::pool_of(c.cat, &n);
        if (!pool || n <= 0) return out;
        static const int LEN[] = {1800, 3600, 3600, 3600, 5400, 7200};
        for (long long day = static_cast<long long>(std::floor(from / 86400.0)); day * 86400.0 < to; day++) {
            uint64_t s = mix(static_cast<uint64_t>(channel) * 1000003ULL + static_cast<uint64_t>(day + 100000));
            double t = static_cast<double>(day) * 86400.0, end = t + 86400.0;
            int last = -1;
            while (t < end) {
                s = mix(s);
                double d = LEN[s % 6];
                if (t + d > end || end - (t + d) < 1800) d = end - t;
                s = mix(s);
                int k = static_cast<int>(s % static_cast<uint64_t>(n));
                if (k == last) k = (k + 1) % n;
                if (t + d >= end) {  // the day's last programme must not be the next day's first
                    int next_first = first_pick(channel, day + 1, n);
                    while (k == last || k == next_first) k = (k + 1) % n;
                }
                last = k;
                if (t + d > from && t < to) out.push_back({t, t + d, &pool[k]});
                t += d;
            }
        }
        return out;
    }
    // Which programme a day starts with (the same rule as in schedule()).
    static int first_pick(int channel, long long day, int n) {
        uint64_t s = mix(static_cast<uint64_t>(channel) * 1000003ULL + static_cast<uint64_t>(day + 100000));
        s = mix(s);  // (its length)
        s = mix(s);
        return static_cast<int>(s % static_cast<uint64_t>(n));
    }
    Json short_epg(const Json& id, int limit) override {
        double n = now();
        Json a = Json::array();
        int count = 0;
        for (const auto& s : schedule(stream_no(id), n - 86400.0, n + 3 * 86400.0)) {
            if (s.stop <= n) continue;
            a.push(listing(s, n));
            if (++count >= limit) break;
        }
        return a;
    }
    Json epg_table(const Json& id) override {
        double n = now();
        double day0 = std::floor(n / 86400.0) * 86400.0;
        Json a = Json::array();
        for (const auto& s : schedule(stream_no(id), day0 - DAYS_BACK * 86400.0, day0 + (DAYS_AHEAD + 1) * 86400.0)) a.push(listing(s, n));
        return a;
    }

    // ---- films
    Json vod_categories() override {
        Json a = Json::array();
        for (const auto& c : demo::FILM_CATS) a.push(category(c.id, c.name));
        return a;
    }
    Json vod_streams(const Json& category) override {
        std::string want = wanted(category);
        Json a = Json::array();
        for (const auto& f : demo::FILMS) {
            if (!want.empty() && std::to_string(f.cat) != want) continue;
            Json r = Json::object();
            r.set("num", static_cast<int64_t>(f.id));
            r.set("name", f.name);
            r.set("stream_type", "movie");
            r.set("stream_id", static_cast<int64_t>(f.id));
            r.set("stream_icon", art("film_" + std::to_string(f.id) + ".jpg"));
            r.set("rating", rating_text(f.rating));
            r.set("rating_5based", f.rating / 2);
            r.set("added", std::to_string(static_cast<long long>(now() - (f.id * 2 + 1) * 86400.0)));  // newest first by id
            r.set("category_id", std::to_string(f.cat));
            r.set("container_extension", "mkv");
            r.set("year", std::to_string(f.year));
            r.set("plot", f.plot);
            r.set("cast", f.cast);
            r.set("director", f.director);
            r.set("genre", f.genre);
            a.push(r);
        }
        return a;
    }
    Json vod_info(const Json& id) override {
        long long n = py_int(id).value_or(0);
        if (n < 1 || n > static_cast<long long>(sizeof(demo::FILMS) / sizeof(demo::FILMS[0]))) return Json::object();
        const auto& f = demo::FILMS[n - 1];
        Json info = Json::object();
        info.set("movie_image", art("film_" + std::to_string(f.id) + ".jpg"));
        Json back = Json::array();
        if (!art("film_" + std::to_string(f.id) + "_back.jpg").empty()) back.push(art("film_" + std::to_string(f.id) + "_back.jpg"));
        info.set("backdrop_path", back);
        info.set("plot", f.plot);
        info.set("cast", f.cast);
        info.set("director", f.director);
        info.set("genre", f.genre);
        info.set("releasedate", date_of(f.year, f.id));
        info.set("duration_secs", static_cast<int64_t>(f.mins * 60));
        info.set("duration", hms(f.mins * 60));
        info.set("rating", rating_text(f.rating));
        info.set("country", "United Kingdom");
        info.set("age", f.mins > 100 ? "12" : "PG");
        info.set("bitrate", static_cast<int64_t>(6200));
        Json video = Json::object();
        video.set("codec_name", "h264");
        video.set("width", static_cast<int64_t>(1920));
        video.set("height", static_cast<int64_t>(1080));
        info.set("video", video);
        Json audio = Json::object();
        audio.set("codec_name", "ac3");
        audio.set("channels", static_cast<int64_t>(6));
        info.set("audio", audio);
        Json md = Json::object();
        md.set("stream_id", static_cast<int64_t>(f.id));
        md.set("name", f.name);
        md.set("added", std::to_string(static_cast<long long>(now() - (f.id * 2 + 1) * 86400.0)));
        md.set("category_id", std::to_string(f.cat));
        md.set("container_extension", "mkv");
        Json o = Json::object();
        o.set("info", info);
        o.set("movie_data", md);
        return o;
    }
    std::string vod_url(const Json& id, const Json&) override { return stream(id, 1); }

    // ---- shows
    Json series_categories() override {
        Json a = Json::array();
        for (const auto& c : demo::SHOW_CATS) a.push(category(c.id, c.name));
        return a;
    }
    Json series_list(const Json& category) override {
        std::string want = wanted(category);
        Json a = Json::array();
        for (const auto& s : demo::SHOWS) {
            if (!want.empty() && std::to_string(s.cat) != want) continue;
            Json r = Json::object();
            r.set("num", static_cast<int64_t>(s.id));
            r.set("name", s.name);
            r.set("series_id", static_cast<int64_t>(s.id));
            r.set("cover", art("show_" + std::to_string(s.id) + ".jpg"));
            r.set("plot", s.plot);
            r.set("cast", s.cast);
            r.set("director", "");
            r.set("genre", s.genre);
            r.set("releaseDate", date_of(s.year, s.id));
            r.set("last_modified", std::to_string(static_cast<long long>(now() - s.id * 86400.0)));
            r.set("rating", rating_text(s.rating));
            r.set("rating_5based", s.rating / 2);
            Json back = Json::array();
            if (!art("show_" + std::to_string(s.id) + "_back.jpg").empty()) back.push(art("show_" + std::to_string(s.id) + "_back.jpg"));
            r.set("backdrop_path", back);
            r.set("episode_run_time", "45");
            r.set("category_id", std::to_string(s.cat));
            a.push(r);
        }
        return a;
    }
    Json series_info(const Json& id) override {
        long long n = py_int(id).value_or(0);
        if (n < 1 || n > static_cast<long long>(sizeof(demo::SHOWS) / sizeof(demo::SHOWS[0]))) return Json::object();
        const auto& s = demo::SHOWS[n - 1];
        std::string cover = art("show_" + std::to_string(s.id) + ".jpg"), back_url = art("show_" + std::to_string(s.id) + "_back.jpg");
        Json info = Json::object();
        info.set("name", s.name);
        info.set("cover", cover);
        info.set("plot", s.plot);
        info.set("cast", s.cast);
        info.set("director", "");
        info.set("genre", s.genre);
        info.set("releaseDate", date_of(s.year, s.id));
        info.set("rating", rating_text(s.rating));
        info.set("episode_run_time", "45");
        Json back = Json::array();
        if (!back_url.empty()) back.push(back_url);
        info.set("backdrop_path", back);
        Json eps = Json::object();
        Json seasons = Json::array();
        for (int season = 1; season <= s.seasons; season++) {
            Json list = Json::array();
            for (int ep = 1; ep <= EPISODES; ep++) {
                uint64_t h = mix(static_cast<uint64_t>(s.id) * 7919ULL + static_cast<uint64_t>(season) * 104729ULL + static_cast<uint64_t>(ep));
                std::string title = std::string("The ") + demo::ADJ[h % 16] + " " + demo::NOUN[(h >> 8) % 16];
                std::string plot = demo::EP_PLOTS[(h >> 16) % 8];
                plot = replace(plot, "{h}", s.hero);
                plot = replace(plot, "{n2}", std::string("the ") + demo::NOUN[(h >> 24) % 16]);
                if (!plot.empty() && plot[0] >= 'a' && plot[0] <= 'z') plot[0] = static_cast<char>(plot[0] - 32);
                Json info_e = Json::object();
                info_e.set("plot", plot);
                info_e.set("duration", "00:45:00");
                info_e.set("duration_secs", static_cast<int64_t>(2700));
                info_e.set("releasedate", date_of(s.year + season - 1, s.id + ep));
                if (!back_url.empty()) info_e.set("movie_image", back_url);
                Json e = Json::object();
                e.set("id", std::to_string(static_cast<long long>(s.id) * 10000 + season * 100 + ep));
                e.set("episode_num", static_cast<int64_t>(ep));
                e.set("title", title);
                e.set("container_extension", "mp4");
                e.set("info", info_e);
                e.set("season", static_cast<int64_t>(season));
                list.push(e);
            }
            eps.set(std::to_string(season), list);
            Json sj = Json::object();
            sj.set("season_number", static_cast<int64_t>(season));
            sj.set("name", "Season " + std::to_string(season));
            seasons.push(sj);
        }
        Json o = Json::object();
        o.set("seasons", seasons);
        o.set("info", info);
        o.set("episodes", eps);
        return o;
    }
    std::string episode_url(const Json& id, const Json&) override { return stream(id, 2); }

    double now() const { return clock_ ? clock_() : static_cast<double>(std::time(nullptr)); }

private:
    std::string art_dir_;
    std::function<double()> clock_;

    static uint64_t mix(uint64_t x) {  // a small, steady scrambler (the same on every computer)
        x += 0x9E3779B97F4A7C15ULL;
        x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
        x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
        return x ^ (x >> 31);
    }
    static std::string wanted(const Json& category) {  // "" = every one
        if (!category.truthy()) return "";
        return py_str(category);
    }
    static Json category(int id, const char* name) {
        Json c = Json::object();
        c.set("category_id", std::to_string(id));
        c.set("category_name", name);
        c.set("parent_id", static_cast<int64_t>(0));
        return c;
    }
    static int stream_no(const Json& id) { return static_cast<int>(py_int(id).value_or(0)); }
    static std::string stream(const Json& id, int salt) {
        long long n = py_int(id).value_or(0);
        const size_t count = sizeof(demo::STREAMS) / sizeof(demo::STREAMS[0]);
        return demo::STREAMS[static_cast<size_t>((n + salt) % static_cast<long long>(count) + static_cast<long long>(count)) % count];
    }
    static std::string rating_text(double r) {
        char b[16];
        std::snprintf(b, sizeof b, "%.1f", r);
        return b;
    }
    static std::string date_of(int year, int k) {
        char b[32];
        std::snprintf(b, sizeof b, "%04d-%02d-%02d", year, 1 + (k * 5) % 12, 1 + (k * 7) % 27);
        return b;
    }
    static std::string hms(int secs) {
        char b[16];
        std::snprintf(b, sizeof b, "%02d:%02d:%02d", secs / 3600, secs / 60 % 60, secs % 60);
        return b;
    }
    static std::string replace(std::string s, const std::string& a, const std::string& b) {
        size_t p = 0;
        while ((p = s.find(a, p)) != std::string::npos) {
            s.replace(p, a.size(), b);
            p += b.size();
        }
        return s;
    }
    std::string art(const std::string& file) const {  // a file:// address for one picture, "" when there is no folder
        if (art_dir_.empty()) return "";
        std::string p = art_dir_;
        for (char& c : p)
            if (c == '\\') c = '/';
        while (p.size() > 1 && p.back() == '/') p.pop_back();
        return std::string("file://") + (p[0] == '/' ? "" : "/") + p + "/" + file;
    }
    Json listing(const Slot& s, double n) const {
        Json r = Json::object();
        r.set("id", std::to_string(static_cast<long long>(s.start)));
        r.set("title", s.prog->title);
        r.set("description", s.prog->desc);
        r.set("lang", "en");
        r.set("start_timestamp", std::to_string(static_cast<long long>(s.start)));
        r.set("stop_timestamp", std::to_string(static_cast<long long>(s.stop)));
        r.set("now_playing", static_cast<int64_t>(s.start <= n && n < s.stop ? 1 : 0));
        r.set("has_archive", static_cast<int64_t>(s.stop <= n ? 1 : 0));
        r.set("_plain", true);  // the text is not base64, as the real providers' is
        return r;
    }
};

}  // namespace arm
