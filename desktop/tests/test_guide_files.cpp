// The parts of the guide that only this program has: its own index file (round trip, damage), the cache folder clean-up of the new file name,
// and a guide loaded from a restart. (What the Python guide also does is compared against it by run.sh.)
#include <cstdio>
#include <filesystem>
#include <random>
#include "../core/epg_guide.h"
using namespace arm;
using namespace arm::epg;
namespace fs = std::filesystem;
static int checks = 0, failures = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static std::string doc(int channels, int per, int64_t t0) {
    std::string d = "<?xml version=\"1.0\"?><tv>";
    for (int c = 0; c < channels; c++) d += "<channel id=\"c" + std::to_string(c) + "\"><display-name>Chan " + std::to_string(c) + "</display-name></channel>";
    auto stamp = [](int64_t t) { std::time_t tt = static_cast<std::time_t>(t); std::tm tm{}; gmtime_r(&tt, &tm); char b[32]; std::strftime(b, sizeof b, "%Y%m%d%H%M%S +0000", &tm); return std::string(b); };
    for (int c = 0; c < channels; c++)
        for (int i = 0; i < per; i++)
            d += "<programme start=\"" + stamp(t0 + i * 1800) + "\" stop=\"" + stamp(t0 + i * 1800 + 1800) + "\" channel=\"c" + std::to_string(c) + "\"><title>Show " + std::to_string(i % 7) + "</title><desc>Text \xC3\xA9 " + std::to_string(i % 5) + "</desc></programme>";
    return d + "</tv>";
}
static bool same(const GuideData& a, const GuideData& b) {
    if (a.by_id.size() != b.by_id.size() || a.by_name != b.by_name) return false;
    for (size_t i = 0; i < a.by_id.size(); i++) {
        if (a.by_id[i].first != b.by_id[i].first) return false;
        const auto &x = *a.by_id[i].second, &y = *b.by_id[i].second;
        if (x.starts != y.starts || x.stops != y.stops || x.size() != y.size()) return false;
        for (size_t k = 0; k < x.size(); k++) if (x.title(k) != y.title(k) || x.desc(k) != y.desc(k)) return false;
    }
    return true;
}

static void trimming_frees_the_text() {
    const double now = 1750000000;
    std::string d = "<tv><channel id=\"c\"><display-name>C</display-name></channel>";
    auto stamp = [](double t) { std::time_t tt = static_cast<std::time_t>(t); std::tm tm{}; gmtime_r(&tt, &tm); char b[32]; std::strftime(b, sizeof b, "%Y%m%d%H%M%S +0000", &tm); return std::string(b); };
    for (int i = 0; i < 240; i++) {
        double t = now - 5 * 86400 + i * 3600;
        d += "<programme start=\"" + stamp(t) + "\" stop=\"" + stamp(t + 3600) + "\" channel=\"c\"><title>Title " + std::to_string(i) + "</title><desc>" + std::string(200, 'x') + std::to_string(i) + "</desc></programme>";
    }
    auto whole = std::make_shared<const GuideData>(parse_xmltv(d + "</tv>", 7, now));
    auto bare = trim_guide(whole, 7, false, now);
    CHECK(bare->pool->arena().size() < whole->pool->arena().size() / 10);
    CHECK(bare->find("c")->title(5) == whole->find("c")->title(5) && bare->find("c")->desc(5).empty());
    auto recent = trim_guide(whole, 1, true, now);
    size_t cut = whole->find("c")->size() - recent->find("c")->size();
    CHECK(cut > 50 && recent->pool->arena().size() < whole->pool->arena().size());
    for (size_t i = 0; i < recent->find("c")->size(); i++)
        CHECK(recent->find("c")->title(i) == whole->find("c")->title(i + cut) && recent->find("c")->desc(i) == whole->find("c")->desc(i + cut));
}
static void unpacking_stops_at_the_limit() {
    std::string packed = gzip_bytes(std::string(1000000, 'a'));
    CHECK(gunzip_all(packed, 1000000).size() == 1000000);
    bool refused = false;
    try { gunzip_all(packed, 999999); } catch (const GuideError&) { refused = true; }
    CHECK(refused);
    CHECK(gz::decompress(packed, 1000000) && !gz::decompress(packed, 999999));
}

int main() {
    trimming_frees_the_text();
    unpacking_stops_at_the_limit();
    const double now = static_cast<double>(std::time(nullptr));
    GuideData g = parse_xmltv(doc(6, 60, static_cast<int64_t>(now) - 3600), 7, now);
    CHECK(g.by_id.size() == 6);
    std::string blob = index_blob(g);
    auto back = read_index_blob(blob);
    CHECK(back.has_value());
    CHECK(back && same(g, *back));
    // an empty guide round-trips too
    GuideData empty = parse_xmltv("<tv/>", 7, now);
    auto eb = read_index_blob(index_blob(empty));
    CHECK(eb && eb->by_id.empty());
    // damage: every cut and a spread of changed bytes is refused (or, for a change that leaves a valid file, still a guide) - never a crash
    int refused = 0, tried = 0;
    for (size_t cut = 0; cut < blob.size(); cut += std::max<size_t>(1, blob.size() / 200)) { tried++; if (!read_index_blob(blob.substr(0, cut))) refused++; }
    CHECK(refused == tried);
    std::mt19937 rng(7);
    int flips = 0, kept = 0;
    for (int i = 0; i < 400; i++) {
        std::string b = blob;
        b[rng() % b.size()] ^= static_cast<char>(1 + rng() % 255);
        auto r = read_index_blob(b);
        flips++; if (r) kept++;
    }
    CHECK(kept * 20 < flips);                       // gzip's checksum refuses nearly all of them
    CHECK(!read_index_blob("") && !read_index_blob("ARMIDX") && !read_index_blob("garbage garbage garbage"));
    {   // a version from the future
        std::string b = blob; b[6] = '\x02';
        CHECK(!read_index_blob(b));
    }
    // the folder clean-up knows the new file name
    std::string d = "/tmp/cc_guide_files"; std::error_code ec; fs::remove_all(d, ec); fs::create_directories(d);
    for (const char* n : {"epg_a.xml", "epg_a.xml.armidx", "epg_b.xml", "epg_b.xml.armidx", "epg_b.xml.pkl", "epg_default.xml.armidx", "epg_c.xml.part", "keep.txt"}) fsu::write(d + "/" + n, "x");
    CHECK(prune_epg_caches(d, {"a"}) == 3);
    CHECK(fsu::exists(d + "/epg_a.xml") && fsu::exists(d + "/epg_a.xml.armidx") && !fsu::exists(d + "/epg_b.xml.armidx") && fsu::exists(d + "/epg_default.xml.armidx") && fsu::exists(d + "/epg_c.xml.part"));

    // a guide, a restart: the second one loads from the index file without any download
    fs::remove_all(d, ec); fs::create_directories(d);
    struct Feed : HttpTransport {
        std::string body; int calls = 0;
        HttpResponse get(const std::string&, const Params&, double, double) override { calls++; HttpResponse r; r.body = body; return r; }
    } feed;
    feed.body = doc(3, 40, static_cast<int64_t>(now) - 3600);
    double wall = now;
    auto make = [&] {
        Origin o; o.has_epg_url = true; o.epg_url = [] { return std::string("http://x.example/g.xml"); };
        auto gd = std::make_unique<XmltvGuide>(o, "", d + "/epg_p.xml", &feed);
        gd->wall = [&wall] { return wall; };
        return gd;
    };
    auto a = make();
    CHECK(a->ensure_loaded());
    CHECK(feed.calls == 1);
    CHECK(fsu::exists(d + "/epg_p.xml") && fsu::exists(d + "/epg_p.xml.armidx"));
    auto b = make();
    CHECK(b->ensure_loaded());
    CHECK(feed.calls == 1);                         // from the files
    Json item = Json::object(); item.set("epg_channel_id", Json("c1"));
    CHECK(!b->current_programme(item).is_null());
    CHECK(b->listings_for(item, 5).size() == 5);
    // the index damaged: the XML next to it is read again, still no download
    fsu::write(d + "/epg_p.xml.armidx", "garbage");
    auto c = make();
    CHECK(c->ensure_loaded() && feed.calls == 1);
    CHECK(fsu::read(d + "/epg_p.xml.armidx")->compare(0, 6, "ARMIDX") == 0);       // and the index written again
    // the cache is old: loaded from disk at once, but a new one is fetched
    wall = now + 7 * 3600;
    auto e = make();
    CHECK(e->ensure_loaded() && feed.calls == 2);
    // a guide that cannot be fetched keeps the old one
    feed.body = "<html>nope</html>";
    wall = now + 20 * 3600;
    auto f = make();
    CHECK(f->ensure_loaded() && f->is_loaded());
    std::printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
