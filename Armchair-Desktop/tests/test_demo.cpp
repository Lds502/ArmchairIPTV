// The demo provider (core/demo_client.h): what it sends has the shape the app reads, and its guide is a continuous week.
#include <cstdio>
#include <set>
#include "../core/demo_client.h"
using namespace arm;
static int fails = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { fails++; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main() {
    const double NOW = 1798450000.0;  // a Monday morning in December 2026
    ShowcaseClient c("/tmp/art", [&] { return NOW; });
    // live
    CHECK(c.live_categories().size() == 6);
    Json all = c.live_streams(Json());
    CHECK(all.size() == 24);
    CHECK(c.live_streams(Json("1")).size() == 4);
    std::set<std::string> ids;
    for (const auto& r : all.items()) {
        Json ch = chan_of(r);
        CHECK(ch.truthy());
        ids.insert(py_str(r.get("stream_id")));
        CHECK(py_str(r.get("stream_icon")).compare(0, 17, "file:///tmp/art/l") == 0);
        CHECK(py_int(r.get("tv_archive")).value_or(0) == 1);
        CHECK(Catalog::archive_days(ch) == 3);
        CHECK(c.live_url(r.get("stream_id"), "").compare(0, 8, "https://") == 0);
    }
    CHECK(ids.size() == 24);
    // the guide: a week, back to back, with one programme running now
    for (int id = 1; id <= 24; id++) {
        Json t = c.epg_table(Json(static_cast<int64_t>(id)));
        CHECK(t.size() > 40);
        double prev = 0, first = 1e18, last = 0;
        int now_playing = 0;
        std::string last_title;
        for (const auto& e : t.items()) {
            double a = epg_time(e, "start_timestamp", "start").value_or(0), b = epg_time(e, "stop_timestamp", "end").value_or(0);
            CHECK(b > a);
            if (prev) CHECK(a == prev);  // no gap, no overlap
            prev = b;
            first = std::min(first, a);
            last = std::max(last, b);
            if (e.get("now_playing").integer() == 1) now_playing++;
            CHECK(e.get("_plain").truthy() && !py_str(e.get("title")).empty() && !py_str(e.get("description")).empty());
            if (!last_title.empty()) CHECK(py_str(e.get("title")) != last_title);  // the same programme twice in a row looks wrong
            last_title = py_str(e.get("title"));
        }
        CHECK(now_playing == 1);
        CHECK(first <= NOW - 3 * 86400.0 + 86400.0 && last >= NOW + 3 * 86400.0);
        Json s = c.short_epg(Json(static_cast<int64_t>(id)), 4);
        CHECK(s.size() == 4 && s.at(0).get("now_playing").integer() == 1);
        double a0 = epg_time(s.at(0), "start_timestamp", "start").value_or(0), b0 = epg_time(s.at(0), "stop_timestamp", "end").value_or(0);
        CHECK(a0 <= NOW && NOW < b0);
    }
    // the same on every call
    CHECK(c.epg_table(Json(static_cast<int64_t>(5))).dump() == c.epg_table(Json(static_cast<int64_t>(5))).dump());
    CHECK(c.timeshift_urls(Json(static_cast<int64_t>(3)), NaiveTime(), 60).size() == 1);
    // films
    CHECK(c.vod_categories().size() == 6);
    Json films = c.vod_streams(Json(""));
    CHECK(films.size() == 36 && c.vod_streams(Json("4")).size() == 6);
    for (const auto& r : films.items()) {
        Json row = vod_row(r, true);
        CHECK(row.truthy() && !py_str(row.get("name")).empty() && py_str(row.get("icon")).compare(0, 21, "file:///tmp/art/film_") == 0);
        CHECK(!py_str(row.get("year")).empty() && !py_str(row.get("rating")).empty());
    }
    Json fi = c.vod_info(Json(static_cast<int64_t>(6)));
    CHECK(fi.get("info").get("plot").truthy() && fi.get("info").get("backdrop_path").size() == 1 && fi.get("movie_data").get("container_extension").truthy());
    CHECK(file_rows("mkv", fi.get("info")).size() >= 4);
    CHECK(c.vod_info(Json(static_cast<int64_t>(99))).size() == 0);
    // shows
    CHECK(c.series_categories().size() == 6);
    Json shows = c.series_list(Json(""));
    CHECK(shows.size() == 15);
    for (const auto& r : shows.items()) CHECK(vod_row(r, false).truthy());
    for (int id = 1; id <= 15; id++) {
        Json si = c.series_info(Json(static_cast<int64_t>(id)));
        Json eps = si.get("episodes");
        CHECK(eps.size() >= 2);
        std::set<std::string> seen;
        for (const auto& kv : eps.members()) {
            CHECK(kv.second.size() == 8);
            for (const auto& e : kv.second.items()) {
                CHECK(seen.insert(py_str(e.get("id"))).second);
                CHECK(!py_str(e.get("title")).empty() && !py_str(e.get("info").get("plot")).empty());
                CHECK(c.episode_url(e.get("id"), Json("mp4")).compare(0, 8, "https://") == 0);
            }
        }
    }
    // no folder: no pictures, and nothing breaks
    ShowcaseClient bare("", [&] { return NOW; });
    CHECK(py_str(bare.vod_streams(Json("")).at(0).get("stream_icon")).empty() && bare.live_streams(Json()).size() == 24);
    std::printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
