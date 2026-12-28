#include <cstdio>
#include "../core/app_source.h"
using namespace arm;
static int fails = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { fails++; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
struct Flaky : HttpTransport {
    int calls = 0, fail_first = 2;
    HttpResponse get(const std::string&, const Params&, double, double) override {
        calls++;
        if (calls <= fail_first) throw NetError("Timeout", "slow");
        HttpResponse r; r.status = 200; r.body = "{}"; return r;
    }
    void apply_session(const std::string&, const Params&, const std::string&) override {}
};
int main() {
    MemorySettings s;
    CHECK(playlist_rows(s).empty());
    bool none = false; try { PlaylistStore st(s); pick_playlist(st); } catch (const NoPlaylists&) { none = true; }
    CHECK(none);
    Json a = build_playlist("http://host.example:8080", "u", "p", "One");
    Json sa = save_playlist(s, a);
    CHECK(sa.get("id").truthy());
    Json again = a; again.set("name", "Renamed");
    Json sb = save_playlist(s, again);                       // same login: reused
    CHECK(py_str(sb.get("id")) == py_str(sa.get("id")));
    CHECK(PlaylistStore(s).playlists().size() == 1);
    Json b = build_playlist("http://other.example", "x", "y", "Two");
    Json sc = save_playlist(s, b);
    auto rows = playlist_rows(s);
    CHECK(rows.size() == 2 && rows[1].get("active").truthy() && !rows[0].get("active").truthy());
    CHECK(py_str(rows[0].get("where")) == "host.example:8080" && py_str(rows[0].get("kindName")) == "Xtream");
    CHECK(py_str(rows[0].get("name")) == "Renamed");
    { PlaylistStore st(s); CHECK(py_str(pick_playlist(st, "TWO").get("id")) == py_str(sc.get("id")));
      bool bad = false; try { pick_playlist(st, "nope"); } catch (const SourceError& e) { bad = std::string(e.what()).find("No playlist called 'nope'. Saved: Renamed, Two") == 0; } CHECK(bad); }
    CHECK(activate_playlist(s, py_str(sa.get("id"))) && !activate_playlist(s, "zzz"));
    CHECK(py_str(PlaylistStore(s).active()->get("id")) == py_str(sa.get("id")));
    Json up = Json::object(); up.set("name", "Third"); up.set("server", "http://h3"); up.set("username", "q");
    Json u = update_playlist(s, py_str(sc.get("id")), up);
    CHECK(py_str(u.get("name")) == "Third" && py_str(u.get("password")) == "");
    bool gone = false; try { update_playlist(s, "zzz", up); } catch (const SourceError& e) { gone = std::string(e.what()) == "That playlist is gone."; } CHECK(gone);
    CHECK(remove_playlist(s, py_str(sa.get("id"))) == py_str(sc.get("id")));
    CHECK(remove_playlist(s, py_str(sc.get("id"))) == "");
    CHECK(playlist_rows(s).empty());
    CHECK(describe_error(NetError("HTTPError", "x", 460)).find("(460)") != std::string::npos);
    CHECK(describe_error(NetError("HTTPError", "x", 429)).find("(429, too many requests)") != std::string::npos);
    CHECK(describe_error(NetError("HTTPError", "x", 403), "h.example") == "h.example answered HTTP 403 Forbidden. Check the login, and try --user-agent (some providers refuse clients they don't recognise).");
    CHECK(describe_error(NetError("HTTPError", "x", 404), "h") == "h answered HTTP 404 Not Found.");
    CHECK(describe_error(NetError("Timeout", "x")) == "The provider took too long to answer.");
    CHECK(describe_error(NetError("ConnectionError", "http://h/player_api.php?username=bob&password=sekret")).find("sekret") == std::string::npos);
    CHECK(describe_error(ParseError("x")).find("wasn't an Xtream reply") != std::string::npos);
    CHECK(describe_error(SourceError("words")) == "words");
    Flaky f; PatientHttp p(f); std::vector<std::string> lg; p.log = [&](const std::string& t) { lg.push_back(t); };
    HttpResponse r = p.get("http://h/player_api.php", {{"action", "get_vod_streams"}}, 10, 60);
    CHECK(r.status == 200 && f.calls == 3 && lg.size() == 2);
    Flaky g; PatientHttp q(g); bool thrown = false;
    try { q.get("http://h/player_api.php", {{"action", "get_live_streams"}}, 10, 60); } catch (const NetError&) { thrown = true; }
    CHECK(thrown && g.calls == 1);                           // a whole list is not retried
    std::printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
