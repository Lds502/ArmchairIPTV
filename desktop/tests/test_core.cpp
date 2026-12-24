#include <cstdio>
#include <cstdlib>
#include <string>
#include "../core/json_value.h"
#include "../core/xml.h"
#include "../core/http.h"
#include "../core/sha1.h"
#include "../core/json_rows.h"
#include "../core/table.h"
#include "../core/search.h"
#include "../core/xmltv.h"
#include "../core/timeutil.h"
#include "../core/catalog_logic.h"
using namespace arm;

static int failures = 0, checks = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { checks++; auto _a = (a); auto _b = (b); if (!(_a == _b)) { failures++; std::printf("FAIL %s:%d  %s != %s\n", __FILE__, __LINE__, #a, #b); } } while (0)

static void test_ids() {
    IdSet s;
    CHECK(s.add(Json(1)) && !s.add(Json(1.0)) && !s.add(Json(true)));
    CHECK(s.add(Json("1")) && s.has(Json("1")) && !s.has(Json("2")));
    CHECK(s.add(*Json::parse("[1]")) && !s.add(*Json::parse("[1.0]")) && s.add(*Json::parse("[2]")));
}
static void test_time() {
    CHECK_EQ(parse_xmltv_time("19700101000000 +0000"), 0 + 0);        // epoch parses to 0, same as "not a time"
    CHECK_EQ(parse_xmltv_time("20000101000000 +0000"), 946684800);
    CHECK_EQ(parse_xmltv_time("20000101010000 +0100"), 946684800);    // an hour ahead of UTC
    CHECK_EQ(parse_xmltv_time("20000101000000 -0530"), 946684800 + 19800);
    CHECK_EQ(parse_xmltv_time("20000101000000"), 946684800);          // no offset: taken as UTC
    CHECK_EQ(parse_xmltv_time("20240229120000 +0000"), 1709208000);   // a leap day
    CHECK_EQ(parse_xmltv_time("junk"), 0);
    CHECK_EQ(parse_xmltv_time("2000010100000x +0000"), 0);
}

static void test_json() {
    struct F { size_t row; std::string k, v; char kind; };
    std::vector<F> got;
    auto run = [&](const char* txt, std::string* err = nullptr) {
        got.clear();
        return JsonRows::parse(txt, [&](size_t r, std::string_view k, std::string_view v, char kd) {
            got.push_back({r, std::string(k), std::string(v), kd});
        }, err);
    };
    CHECK(run("[]"));
    CHECK(got.empty());
    CHECK(run("[{\"a\":\"x\",\"n\":12,\"f\":1.5,\"t\":true,\"z\":null},{\"a\":\"y\"}]"));
    CHECK_EQ(got.size(), 6u);
    CHECK_EQ(got[0].v, std::string("x"));
    CHECK_EQ(got[1].v, std::string("12"));
    CHECK_EQ(got[1].kind, 'n');
    CHECK_EQ(got[4].v, std::string(""));          // null is empty
    CHECK_EQ(got[5].row, 1u);
    CHECK(run("[{\"a\":\"q\\\"uote\\\\ \\n \\u00e9 \\u20ac \\ud83d\\ude00 \\/\"}]"));
    CHECK_EQ(got[0].v, std::string("q\"uote\\ \n \xC3\xA9 \xE2\x82\xAC \xF0\x9F\x98\x80 /"));
    CHECK(run("[{\"a\":[1,2,{\"b\":\"]\"}],\"c\":{\"d\":\"}\"},\"e\":\"after\"}]"));
    CHECK_EQ(got.size(), 3u);
    CHECK_EQ(got[0].kind, 'x');
    CHECK_EQ(got[2].v, std::string("after"));
    CHECK(run(" [ { \"a\" : \"x\" } , { } , { \"a\" : \"z\" } ] "));
    CHECK_EQ(got.size(), 2u);
    CHECK_EQ(got[1].row, 2u);                     // the empty object still counts as a row
    std::string err;
    CHECK(!run("{\"a\":1}", &err));
    CHECK(!err.empty());
    CHECK(!run("[{\"a\":\"unterminated}]", &err));
    CHECK(!run("[{\"a\":1}", &err));
    CHECK(!run("[{\"a\" 1}]", &err));
    CHECK(!run("[{\"a\":\"\\q\"}]", &err));
}

static void test_table() {
    Table t({{"stream_id", false}, {"name", false}, {"category_id", true}});
    std::string err;
    CHECK(t.load_json("[{\"stream_id\":101,\"name\":\"BBC One\",\"category_id\":\"7\",\"skipme\":\"x\"},"
                      "{\"stream_id\":\"-5\",\"name\":\"ITV\",\"category_id\":\"7\"},{\"name\":\"No id\"}]", &err));
    CHECK_EQ(t.rows(), 3u);
    CHECK_EQ(t.get(0, "name"), std::string_view("BBC One"));
    CHECK_EQ(t.get_int(0, 0), 101);
    CHECK_EQ(t.get_int(1, 0), -5);
    CHECK_EQ(t.get_int(2, 0, 42), 42);            // a missing field gives the fallback
    CHECK_EQ(t.get(2, "category_id"), std::string_view(""));
    CHECK_EQ(t.get(1, "nope"), std::string_view(""));
    CHECK_EQ(t.column("skipme"), -1);
    CHECK(t.get(0, 2).data() == t.get(1, 2).data());     // shared words are stored once
    CHECK(t.load_json("[{\"name\":\"only\"}]"));          // loading again replaces
    CHECK_EQ(t.rows(), 1u);
    CHECK(!t.load_json("garbage"));
}

static void test_search() {
    NameIndex idx;
    for (auto n : {"BBC One HD", "BBC TWO", "ITV 1 London", "Canal+ Séries", "CANAL+ FRANÇAIS", "Sky Sports Main Event"}) idx.add(n);
    CHECK_EQ(idx.find("bbc").size(), 2u);
    CHECK_EQ(idx.find("BBC hd").size(), 1u);
    CHECK_EQ(idx.find("  sports   sky ").size(), 1u);      // any order, any spacing
    CHECK_EQ(idx.find("séries").size(), 1u);
    CHECK_EQ(idx.find("SÉRIES").size(), 1u);               // Latin-1 capitals fold
    CHECK_EQ(idx.find("français").size(), 1u);
    CHECK(idx.find("").empty());
    CHECK(idx.find("zzz").empty());
    CHECK_EQ(idx.find("e", 3).size(), 3u);                 // the limit holds
    auto r = idx.find("bbc");
    CHECK_EQ(r[0], 0u);
    CHECK_EQ(r[1], 1u);                                    // in the order added
}

static const char* kXml =
    "<?xml version=\"1.0\"?><tv>"
    "<channel id=\"a.uk\"><display-name>A</display-name></channel>"
    "<programme start=\"20261220100000 +0000\" stop=\"20261220110000 +0000\" channel=\"a.uk\">"
    "<title lang=\"en\">News &amp; Weather</title><desc lang=\"en\">Caf&#233; &#x263A; &lt;live&gt; &quot;q&quot;</desc></programme>"
    "<programme start=\"20261220110000 +0000\" stop=\"20261220120000 +0000\" channel=\"a.uk\"><title>Film</title></programme>"
    "<programme start=\"20261220090000 +0000\" stop=\"20261220100000 +0000\" channel=\"a.uk\"><title>Earlier</title></programme>"
    "<programme start=\"20261222090000 +0000\" stop=\"20261222100000 +0000\" channel=\"a.uk\"><title>Far off</title></programme>"
    "<programme start=\"20261220100000 +0100\" stop=\"20261220110000 +0100\" channel=\"b.uk\"><title>One hour earlier in UTC</title></programme>"
    "<programme start=\"20261220100000 +0000\" channel=\"c.uk\"><title>No stop</title></programme>"
    "<programme start=\"bad\" stop=\"bad\" channel=\"d.uk\"><title>Bad time</title></programme>"
    "</tv>";

static void test_guide() {
    Guide g;
    int64_t t0 = parse_xmltv_time("20261220100000 +0000");
    size_t kept = g.parse(kXml);
    CHECK_EQ(kept, 6u);                                    // the bad-time programme is skipped
    CHECK_EQ(g.channels(), 3u);
    const auto* a = g.programmes("a.uk");
    CHECK(a != nullptr);
    CHECK_EQ(a->size(), 4u);
    CHECK_EQ(g.text((*a)[0].title), std::string_view("Earlier"));   // time order, not file order
    auto nn = g.now_next("a.uk", t0 + 600);
    CHECK(nn.now != nullptr);
    CHECK_EQ(g.text(nn.now->title), std::string_view("News & Weather"));
    CHECK_EQ(g.text(nn.now->desc), std::string_view("Caf\xC3\xA9 \xE2\x98\xBA <live> \"q\""));
    CHECK(nn.next != nullptr);
    CHECK_EQ(g.text(nn.next->title), std::string_view("Film"));
    nn = g.now_next("a.uk", t0 - 100000);                  // before the first programme
    CHECK(nn.now == nullptr);
    CHECK(nn.next != nullptr);
    nn = g.now_next("a.uk", t0 + 5 * 86400);               // after the last
    CHECK(nn.now == nullptr && nn.next == nullptr);
    nn = g.now_next("nope", t0);
    CHECK(nn.now == nullptr && nn.next == nullptr);
    nn = g.now_next("b.uk", t0);                           // 10:00 +0100 is 09:00 UTC, so it has ended by 10:00
    CHECK(nn.now == nullptr);
    nn = g.now_next("b.uk", t0 - 1800);
    CHECK(nn.now != nullptr);
    CHECK_EQ(g.last_stop("a.uk"), parse_xmltv_time("20261222100000 +0000"));
    // keep only a window: drops what ended before it and what starts after it
    kept = g.parse(kXml, t0, t0 + 86400);
    CHECK_EQ(kept, 5u);                                    // a: News, Film, Earlier (ends exactly at the window start); b; c. "Far off" goes.
    CHECK(g.programmes("a.uk")->size() == 3u);
}

static void test_net() {
    { auto x = parse_xml("<?xml version=\"1.0\"?><a><b>hi &amp; bye</b><b>2</b></a>"); CHECK_EQ(x.tag, std::string("a")); CHECK_EQ(x.kids.size(), 2u); CHECK_EQ(child_text(x, "b"), std::string("hi & bye")); CHECK_EQ(x.iter("b").size(), 2u); }
    { bool threw = false; try { parse_xml("<a><b></a>"); } catch (const XmlParseError&) { threw = true; } CHECK(threw); }
    CHECK_EQ(Json(1700000000.0).dump(), std::string("1700000000.0"));
    CHECK_EQ(Json(1e16).dump(), std::string("1e+16"));
    CHECK_EQ(Json(0.0001).dump(), std::string("0.0001"));
    CHECK_EQ(Json(0.00001).dump(), std::string("1e-05"));
    CHECK_EQ(Json(-2.5).dump(), std::string("-2.5"));
    CHECK_EQ(sha1_hex("abc"), std::string("a9993e364706816aba3e25717850c26c9cd0d89d"));
    CHECK_EQ(sha1_hex(""), std::string("da39a3ee5e6b4b0d3255bfef95601890afd80709"));
    CHECK_EQ(sha1_hex(std::string(1000, 'a')), std::string("291e9a6c66994949b57ba5e650361e98fc36b1ba"));
    CHECK_EQ(form_encode({{"username", "bob"}, {"password", "p w+d&\xC3\xA9"}, {"action", "get_live_streams"}, {"category_id", "1/2"}}),
             std::string("username=bob&password=p+w%2Bd%26%C3%A9&action=get_live_streams&category_id=1%2F2"));
    CHECK_EQ(form_encode({{"a", "~._-"}, {"b", "\xE6\x97\xA5\xE6\x9C\xAC"}, {"c", ""}}), std::string("a=~._-&b=%E6%97%A5%E6%9C%AC&c="));
    CHECK_EQ(encoding_from_content_type("text/html"), std::string("iso-8859-1"));
    CHECK_EQ(encoding_from_content_type("application/json"), std::string("utf-8"));
    CHECK_EQ(encoding_from_content_type("text/html; charset=UTF-8"), std::string("utf-8"));
    CHECK_EQ(encoding_from_content_type("application/octet-stream"), std::string(""));
    CHECK_EQ(encoding_from_content_type(""), std::string(""));
}

int main() {
    test_net();
    test_time();
    test_ids();
    test_json();
    test_table();
    test_search();
    test_guide();
    std::printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
