// The saved copy of a playlist's lists: its packed files, what is dropped from memory, and closing a playlist.
#include <chrono>
#include <cstdio>
#include <filesystem>
#include "../core/open_source.h"
using namespace arm;
namespace fs = std::filesystem;
static int checks = 0, failures = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

struct FakePanel : HttpTransport {
    bool down = false;
    int calls = 0;
    HttpResponse get(const std::string&, const Params& params, double, double) override {
        calls++;
        if (down) throw NetError("ConnectionError", "refused");
        std::string action;
        for (const auto& p : params)
            if (p.first == "action") action = p.second;
        HttpResponse r;
        if (action.empty())
            r.body = R"({"user_info":{"auth":1}})";
        else if (action == "get_vod_streams")
            r.body = R"([{"stream_id":1,"name":"One","category_id":"5"},{"stream_id":2,"name":"Two","category_id":"6"}])";
        else if (action == "get_series")
            r.body = R"([{"series_id":9,"name":"Show","category_id":"7"}])";
        else if (action == "get_live_streams")
            r.body = R"([{"stream_id":3,"name":"News","category_id":"1"}])";
        else
            r.body = R"([{"category_id":"1","category_name":"All"}])";
        return r;
    }
};
static fs::path fresh(const char* name) {
    fs::path d = fs::temp_directory_path() / name;
    fs::remove_all(d);
    fs::create_directories(d);
    return d;
}

static void forget_leaves_nothing() {
    fs::path dir = fresh("armchair-test-forget");
    FakePanel net;
    XtreamClient x("http://h", "user", "pass", net);
    CachedClient saved(x, dir.string());
    saved.keep_packed = true;
    saved.refresh(true);
    CHECK(fs::exists(dir / "vod_streams-all.json.gz.pk"));
    saved.forget();
    CHECK(fs::is_empty(dir));
}
static void packed_file_is_replaced_and_checked() {
    fs::path file = fresh("armchair-test-packed") / "list.pk";
    PackedRows::Builder b;
    for (const char* t : {R"({"name":"One"})", R"({"name":"Two"})", R"({"name":"Three"})"}) b.add(*Json::parse(t));
    auto rows = b.done();
    CHECK(rows->save(file.string(), "tag", 1));
    CHECK(rows->save(file.string(), "tag", 2));
    double stamp = 0;
    CHECK(PackedRows::load(file.string(), "tag", &stamp) && stamp == 2);

    std::string bytes = *fsu::read(file.string());
    uint32_t two = 14;
    size_t at = bytes.find(std::string(reinterpret_cast<const char*>(&two), 4));
    CHECK(at != std::string::npos);
    bytes[at + 3] = '\x7f';
    fsu::write(file.string(), bytes);
    CHECK(!PackedRows::load(file.string(), "tag", nullptr));
}
static void lists_survive_an_outage_after_a_save() {
    fs::path dir = fresh("armchair-test-outage");
    FakePanel net;
    XtreamClient x("http://h", "user", "pass", net, (dir / "lists_1.json").string());
    double now = 1700000000;
    x.wall = [&] { return now; };
    CachedClient saved(x, (dir / "saved").string());
    saved.now = x.wall;
    CHECK(saved.vod_streams(Json("")).size() == 2);
    int calls = net.calls;
    CHECK(x.vod_streams(Json("")).size() == 2);
    CHECK(net.calls == calls);
    now += 3600;
    net.down = true;
    CHECK(x.vod_streams(Json("")).size() == 2);
}
static void a_saved_list_is_not_kept_twice() {
    fs::path dir = fresh("armchair-test-twice");
    FakePanel net;
    XtreamClient x("http://h", "user", "pass", net);
    CachedClient saved(x, (dir / "saved").string());
    CHECK(saved.vod_streams(Json("")).size() == 2);
    int calls = net.calls;
    CHECK(saved.vod_streams(Json("")).size() == 2);
    CHECK(net.calls == calls);
    x.vod_streams(Json(""));
    CHECK(net.calls == calls + 1);
}
static void closing_does_not_wait_for_the_renewal() {
    fs::path dir = fresh("armchair-test-close");
    MemorySettings settings;
    OpenOptions o;
    o.server = "http://h";
    o.user = "user";
    o.password = "pass";
    o.cache_root = dir.string();
    o.deps.new_http = [] { return std::make_unique<FakePanel>(); };
    o.deps.settings = &settings;
    auto first = open_source(settings, o);
    first->catalog->vod_items("movies", "");
    first.reset();
    auto again = open_source(settings, o);
    CHECK(again->renewer.joinable());
    auto t0 = std::chrono::steady_clock::now();
    again.reset();
    CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::seconds(1));
}

int main() {
    forget_leaves_nothing();
    packed_file_is_replaced_and_checked();
    lists_survive_an_outage_after_a_save();
    a_saved_list_is_not_kept_twice();
    closing_does_not_wait_for_the_renewal();
    std::printf("saved lists: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
