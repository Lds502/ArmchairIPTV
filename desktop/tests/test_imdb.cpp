// IMDb ratings: the data file is unpacked into the small sorted file, and titles are found in it.
#include <cstdio>
#include <filesystem>
#include <string>
#include "../core/gz.h"
#include "../core/imdb.h"
#include "../core/tmdb.h"
using namespace arm;
static int bad = 0;
#define CHECK(c)                                                  \
    do {                                                          \
        if (!(c)) {                                               \
            std::printf("FAILED line %d: %s\n", __LINE__, #c);    \
            bad++;                                                \
        }                                                         \
    } while (0)
int main() {
    CHECK(imdb::tt_number("tt0111161") == 111161);
    CHECK(imdb::tt_number("tt12345678") == 12345678);
    CHECK(imdb::tt_number("nm0000001") == 0);
    CHECK(imdb::tt_number("tt") == 0);
    CHECK(imdb::tt_number("tt12a") == 0);
    CHECK(imdb::tt_number("tt99999999999") == 0);
    std::string tsv = "tconst\taverageRating\tnumVotes\n";
    tsv += "tt0111161\t9.3\t2900000\r\n";  // a line ending of \r\n is fine
    tsv += "tt0068646\t9.2\t2000000\n";
    for (int i = 0; i < 100500; i++) tsv += "tt" + std::to_string(5000000 + i * 3) + "\t" + std::to_string(1 + (i % 90) / 10.0).substr(0, 3) + "\t10\n";
    tsv += "tt0000001\t5.7\t2";  // the last line has no newline
    std::filesystem::path dir = std::filesystem::temp_directory_path() / "armchair_imdb_test";
    std::filesystem::remove_all(dir);
    std::string err = imdb::build_file(gz::compress(tsv), dir / "r.bin");
    CHECK(err.empty());
    imdb::Ratings r(dir / "r.bin");
    CHECK(r.have());
    CHECK(r.count() == 100503);
    CHECK(r.rating("tt0111161") && *r.rating("tt0111161") == 9.3);
    CHECK(r.rating("tt0068646") && *r.rating("tt0068646") == 9.2);
    CHECK(r.rating("tt0000001") && *r.rating("tt0000001") == 5.7);
    CHECK(!r.rating("tt0999999"));
    CHECK(!r.rating("nope"));
    CHECK(r.rating("tt5000000").has_value());
    CHECK(r.age(static_cast<double>(std::time(nullptr))) >= -5 && r.age(static_cast<double>(std::time(nullptr))) < 60);
    // too few titles, or something that is not gzip, leaves any earlier file alone
    std::string before = imdb::build_file(gz::compress("tt0111161\t9.3\t1\n"), dir / "r.bin");
    CHECK(!before.empty() && r.count() == 100503);
    CHECK(!imdb::build_file("not gzip", dir / "r2.bin").empty());
    CHECK(!imdb::Ratings(dir / "none.bin").have());
    CHECK(imdb::Ratings(dir / "none.bin").age(1e9) < 0);
    // ---- which IMDb title a provider's name means (Tmdb::imdb_id), against a made-up TMDB
    auto js = [](const char* t) { return *Json::parse(t); };
    tmdb::Tmdb tm("k", "en-GB", "", [&](const std::string& url) -> Json {
        auto has = [&](const char* x) { return url.find(x) != std::string::npos; };
        if (has("/search/movie")) {
            if (has("query=Heat")) return js(R"({"results":[{"id":5,"title":"Heat","release_date":"1986-01-01","popularity":3},{"id":949,"title":"Heat","release_date":"1995-12-15","popularity":40,"vote_average":7.9}]})");
            if (has("query=Dune")) return js(R"({"results":[{"id":1,"title":"Dune","release_date":"1984-12-14","popularity":20},{"id":2,"title":"Dune","release_date":"2021-09-15","popularity":22}]})");
            if (has("query=Alien")) return js(R"({"results":[{"id":3,"title":"Alien","release_date":"1979-05-25","popularity":90},{"id":4,"title":"Alien","release_date":"2010-01-01","popularity":4}]})");
            if (has("query=Old")) return js(R"({"results":[{"id":6,"title":"Old","release_date":"2010-01-01","popularity":9}]})");
            if (has("query=Crappy")) return js(R"({"results":[{"id":8,"title":"Crappy Birthday to You","release_date":"2026-03-01","popularity":5}]})");
            if (has("query=Taken")) return js(R"({"results":[{"id":7,"title":"Something Else","release_date":"2008-01-01","popularity":50}]})");
        }
        if (has("/search/tv")) return js(R"({"results":[{"id":77,"name":"The Show","first_air_date":"2019-03-03","popularity":10}]})");
        if (has("/movie/949")) return js(R"({"imdb_id":"tt0113277"})");
        if (has("/movie/3")) return js(R"({"imdb_id":"tt0078748"})");
        if (has("/movie/8")) return js(R"({"imdb_id":"tt0600001"})");
        if (has("/movie/6")) return js(R"({"imdb_id":"tt1111111"})");
        if (has("/movie/2")) return js(R"({"imdb_id":"tt1160419"})");
        if (has("/tv/77/external_ids")) return js(R"({"imdb_id":"tt7654321"})");
        return Json::object();
    });
    CHECK(tm.imdb_id("movie", Json("EN - Heat (1995)"), std::nullopt) == "tt0113277");  // the year in the name decides
    CHECK(tm.imdb_id("movie", Json("Dune"), std::nullopt).empty());                     // two as popular, no year: blank
    CHECK(tm.imdb_id("movie", Json("Dune (2021)"), std::nullopt) == "tt1160419");
    CHECK(tm.imdb_id("movie", Json("Alien"), std::nullopt) == "tt0078748");              // one far more popular: that one
    CHECK(tm.imdb_id("movie", Json("Old (2001)"), std::nullopt).empty());               // the year is 9 out
    CHECK(tm.imdb_id("movie", Json("Old (2011)"), std::nullopt) == "tt1111111");        // one out is allowed
    CHECK(tm.imdb_id("movie", Json("Taken"), std::nullopt).empty());                    // a different name
    CHECK(tm.imdb_id("tv", Json("The Show"), std::nullopt) == "tt7654321");
    CHECK(tm.imdb_id("movie", Json(""), std::nullopt).empty());
    CHECK(tm.imdb_id("movie", Json("TOP - Crappy Birthday to You (Felicidades) (2026)"), std::nullopt) == "tt0600001");  // the bracketed name is dropped

    // ---- the title list: names are matched on this computer
    {
        std::string rt = "tconst\taverageRating\tnumVotes\n", bt = "tconst\ttitleType\tprimaryTitle\toriginalTitle\tisAdult\tstartYear\tendYear\truntimeMinutes\tgenres\n";
        auto rate = [&](const char* tt, const char* r, long v) { rt += std::string(tt) + "\t" + r + "\t" + std::to_string(v) + "\n"; };
        auto base = [&](const char* tt, const char* type, const char* a, const char* b, const char* y) {
            bt += std::string(tt) + "\t" + type + "\t" + a + "\t" + b + "\t0\t" + y + "\t\\N\t100\tDrama,Crime\n";
        };
        rate("tt0113277", "8.3", 700000); base("tt0113277", "movie", "Heat", "Heat", "1995");
        rate("tt0000005", "5.5", 5000); base("tt0000005", "movie", "Heat", "Heat", "1986");
        rate("tt0087182", "6.3", 400000); base("tt0087182", "movie", "Dune", "Dune", "1984");
        rate("tt1160419", "8.0", 600000); base("tt1160419", "movie", "Dune", "Dune", "2021");
        rate("tt1111111", "6.0", 90000); base("tt1111111", "movie", "Old", "Old", "2010");
        rate("tt7654321", "7.5", 50000); base("tt7654321", "tvSeries", "The Show", "The Show", "2019");
        rate("tt0113247", "8.1", 190000); base("tt0113247", "movie", "Hate", "La Haine", "1995");
        rate("tt0100001", "7.0", 30000); base("tt0100001", "movie", "Tom & Jerry", "Tom & Jerry", "2021");
        rate("tt2000001", "5.0", 1000); base("tt2000001", "movie", "Twin", "Twin", "2000");
        rate("tt2000002", "8.0", 1100); base("tt2000002", "movie", "Twin", "Twin", "2000");
        rate("tt0600001", "3.8", 150); base("tt0600001", "movie", "Crappy Birthday to You", "Felicidades", "2026");
        rate("tt0600002", "6.6", 3000); base("tt0600002", "movie", "Koozhangal", "Koozhangal", "2021");
        rate("tt0700001", "9.4", 99); base("tt0700001", "movie", "Hardly Known", "Hardly Known", "2020");     // under 100 votes: not shown
        rate("tt0700002", "6.4", 100); base("tt0700002", "movie", "Barely Known", "Barely Known", "2020");   // 100 is enough
        rate("tt0300001", "7.7", 9000); base("tt0300001", "tvEpisode", "Heat", "Heat", "1995");  // an episode is not a film
        base("tt0400001", "movie", "Unrated Thing", "Unrated Thing", "2000");                         // no rating: nothing to show
        for (int i = 0; i < 100500; i++) {
            std::string tt = "tt" + std::to_string(5000000 + i * 3);
            rate(tt.c_str(), "6.1", 10 + i);
            base(tt.c_str(), i % 3 ? "movie" : "tvMiniSeries", ("Filler " + std::to_string(i)).c_str(), ("Filler " + std::to_string(i)).c_str(), "2005");
        }
        imdb::Builder rb;
        CHECK(imdb::read_gz(gz::compress(rt), rb));
        rb.finish();
        CHECK(imdb::save_ratings(rb, dir / "r3.bin").empty());
        CHECK(imdb::build_titles(gz::compress(bt), rb.votes, dir / "t3.bin").empty());
        imdb::Titles tt(dir / "t3.bin");
        imdb::Ratings rr(dir / "r3.bin");
        CHECK(tt.have() && tt.count() > 100000);
        auto m = [&](bool show, const char* n, std::optional<long long> y, double p = 0) { return tt.match(show, n, y, p, &rr); };
        CHECK(m(false, "Heat", 1995) == "tt0113277");
        CHECK(m(false, "heat!", 1995) == "tt0113277");                 // case and punctuation do not matter
        CHECK(m(false, "Heat", std::nullopt) == "tt0113277");          // no year: far more votes wins
        CHECK(m(false, "Heat", 1986) == "tt0000005");
        CHECK(m(false, "Dune", std::nullopt).empty());                 // two about as popular, no year: blank
        CHECK(m(false, "Dune", 2021) == "tt1160419");
        CHECK(m(false, "Dune", 1984) == "tt0087182");
        CHECK(m(false, "Old", 2001).empty());                          // the year is 9 out
        CHECK(m(false, "Old", 2011) == "tt1111111");                   // one out is allowed
        CHECK(m(false, "Taken", 2008).empty());                        // not in the list
        CHECK(m(true, "The Show", 2019) == "tt7654321");
        CHECK(m(false, "The Show", 2019).empty());                     // a film is not a show
        CHECK(m(false, "Tom and Jerry", 2021) == "tt0100001");         // & and "and" are the same
        CHECK(m(false, "La Haine", 1995) == "tt0113247");              // the original name works
        CHECK(m(false, "Hate", 1995) == "tt0113247");
        CHECK(m(false, "Unrated Thing", 2000).empty());                // nothing to show without a rating
        CHECK(m(false, "Twin", 2000).empty());                         // a toss-up
        CHECK(m(false, "Twin", 2000, 8.1) == "tt2000002");             // the provider's rating settles it
        CHECK(m(false, "Twin", 2000, 5.2) == "tt2000001");
        CHECK(m(false, "", 2000).empty());
        CHECK(m(false, "Hardly Known", 2020).empty());
        CHECK(m(false, "Barely Known", 2020) == "tt0700002");
        CHECK(m(false, "Crappy Birthday to You (Felicidades)", 2026) == "tt0600001");   // a second name in brackets is dropped
        CHECK(m(false, "Felicidades (Crappy Birthday to You)", 2026) == "tt0600001");   // or the bracketed one is used alone
        CHECK(m(false, "Pebbles (Koozhangal)", 2021) == "tt0600002");
        CHECK(m(false, "Pebbles (Koozhangal)", 2000).empty());                          // the year still has to fit
        {
            std::string w;
            tt.match(false, "Nothing (Else)", 2000, 0, &rr, &w);
            CHECK(w.find("also tried 'Nothing', 'Else'") != std::string::npos);
        }
        {
            std::string w;
            tt.match(false, "Dune", std::nullopt, 0, &rr, &w);
            CHECK(w.find("equally likely") != std::string::npos);
            tt.match(false, "Old", 2001, 0, &rr, &w);
            CHECK(w.find("2010") != std::string::npos);
            tt.match(false, "Taken", 2008, 0, &rr, &w);
            CHECK(w.find("no title of that name") != std::string::npos);
            tt.match(false, "The Show", 2019, 0, &rr, &w);
            CHECK(w.find("only as a show") != std::string::npos || w.find("not a film") != std::string::npos);
            tt.match(false, "Heat", 1995, 0, &rr, &w);
            CHECK(w.rfind("matched tt0113277", 0) == 0);
        }
        CHECK(!imdb::Titles(dir / "nothing.bin").have() && imdb::Titles(dir / "nothing.bin").match(false, "Heat", 1995, 0, nullptr).empty());
        CHECK(!imdb::build_titles("not gzip", rb.votes, dir / "t4.bin").empty());
        // a download that comes in small pieces gives the same file
        {
            std::string gzd = gz::compress(bt);
            imdb::TitleBuilder tb(rb.votes);
            imdb::GzFeed g;
            for (size_t i = 0; i < gzd.size(); i += 777) CHECK(g.feed(gzd.data() + i, std::min<size_t>(777, gzd.size() - i), tb));
            CHECK(g.done());
            CHECK(imdb::save_titles(tb, dir / "t5.bin").empty());
            CHECK(imdb::Titles(dir / "t5.bin").count() == tt.count());
        }
        // what TMDB said is kept
        std::filesystem::path sv = dir / "found.tsv";
        imdb::append_saved(sv, "movie:12", "tt0113277");
        imdb::append_saved(sv, "tv:9", "");
        imdb::append_saved(sv, "movie:12\t3", "tt1");  // a key with a tab is refused
        auto got = imdb::load_saved(sv);
        CHECK(got.size() == 2 && got["movie:12"] == "tt0113277" && got["tv:9"] == "-");
        imdb::forget_misses(sv);
        got = imdb::load_saved(sv);
        CHECK(got.size() == 1 && got.count("movie:12"));
        CHECK(imdb::load_saved(dir / "none.tsv").empty());
    }
    std::filesystem::remove_all(dir);
    std::printf(bad ? "imdb: %d failed\n" : "imdb: all passed\n", bad);
    return bad ? 1 : 0;
}
