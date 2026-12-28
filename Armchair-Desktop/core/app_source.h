// Which playlist the app opens and how the saved ones are kept (backend.py: pick_playlist, playlist_rows,
// save/update/remove/activate_playlist, describe_error, the "patient" connection).
#pragma once
#include <functional>
#include "catalog_logic.h"
#include "http.h"
#include "stores.h"

namespace arm {

// Nothing saved yet: the app should ask for a playlist.
struct NoPlaylists : SourceError {
    using SourceError::SourceError;
};

inline const char* REFUSED_TEXT =
    "Your provider refused the request (460). Check your VPN, and whether another device or app is using the same account.";

// What dopeIPTV's own wording says for its message keys.
inline std::string localized_text(const std::string& key) {
    static const std::map<std::string, std::string> T = {
        {"err_wrong_login", "The server did not accept that username and password."},
        {"err_unexpected_response", "The server's answer was not what an Xtream server sends. Is the address right?"},
        {"err_m3u_no_channels", "That playlist has no channels in it."},
        {"err_provider_cooldown", "The provider is not answering; waiting a moment before asking again."}};
    auto it = T.find(key.substr(0, key.find(' ')));
    return it == T.end() ? key : it->second + (key.find(' ') == std::string::npos ? "" : key.substr(key.find(' ')));
}

inline std::string http_reason(int status) {
    switch (status) {
    case 400: return "Bad Request";
    case 401: return "Unauthorized";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 408: return "Request Timeout";
    case 410: return "Gone";
    case 429: return "Too Many Requests";
    case 460: return "";
    case 500: return "Internal Server Error";
    case 502: return "Bad Gateway";
    case 503: return "Service Unavailable";
    case 504: return "Gateway Timeout";
    default: return "";
    }
}

// What went wrong, in words, with no credentials in it. `host` is the server the failing request went to when known.
inline std::string describe_error(const std::exception& e, const std::string& host = "") {
    if (dynamic_cast<const SourceError*>(&e)) return e.what();
    if (dynamic_cast<const LocalizedError*>(&e)) return localized_text(e.what());
    if (auto* n = dynamic_cast<const NetError*>(&e)) {
        if (n->kind == "HTTPError" && n->status) {
            if (n->status == 460 ||
                n->status == 429) {  // the provider turning the app away: a VPN it dislikes, or too many connections
                std::string t = REFUSED_TEXT;
                if (n->status == 429) t.replace(t.find("(460)"), 5, "(429, too many requests)");
                return t;
            }
            std::string hint =
                (n->status == 401 || n->status == 403 || n->status >= 500)
                    ? " Check the login, and try --user-agent (some providers refuse clients they don't recognise)."
                    : "";
            std::string reason = http_reason(n->status);
            return (host.empty() ? "the provider" : host) + " answered HTTP " + std::to_string(n->status) + " " + reason + "." +
                   hint;
        }
        if (n->kind == "Timeout") return "The provider took too long to answer.";
        if (n->kind == "ConnectionError") return "Can't reach the provider: " + cp_prefix(scrub(n->what()), 150);
        return scrub(n->kind + ": " + n->what());
    }
    if (dynamic_cast<const ParseError*>(&e))
        return "The provider's answer wasn't an Xtream reply - is the address right? (no /c/ or /get.php, just the server)";
    return scrub(std::string("Error: ") + e.what());
}

inline Json pick_playlist(const PlaylistStore& store, const std::string& wanted = "") {
    const auto& items = store.playlists();
    if (items.empty()) throw NoPlaylists("No playlist yet.");
    if (!wanted.empty()) {
        std::string w = py_lower(wanted);
        for (const auto& p : items)
            if (w == py_lower(py_str(or_(p.get("id"), Json("")))) || w == py_lower(py_str(or_(p.get("name"), Json("")))))
                return p;
        std::string names;
        for (size_t i = 0; i < items.size(); i++)
            names += (i ? ", " : "") + py_str(or_(items[i].get("name"), items[i].get("id")));
        throw SourceError("No playlist called " + py_repr(Json(wanted)) + ". Saved: " + names);
    }
    const Json* a = store.active();
    return a ? *a : items[0];
}

inline std::string kind_short(const std::string& k) {
    static const std::map<std::string, std::string> S = {{"xtream", "Xtream"},       {"m3u", "M3U"},
                                                         {"stalker", "Stalker"},     {"enigma2", "Enigma2"},
                                                         {"tvheadend", "Tvheadend"}, {"hdhomerun", "HDHomeRun"}};
    auto it = S.find(k);
    return it == S.end() ? k : it->second;
}
// host part of a URL ("user:pw@host:port" loses the login): urlsplit(server).netloc.rsplit("@", 1)[-1]
inline std::string netloc_host(const std::string& server) {
    size_t a = server.find("://");
    if (a == std::string::npos) return "";
    size_t s = a + 3, e = server.find_first_of("/?#", s);
    std::string nl = server.substr(s, e == std::string::npos ? std::string::npos : e - s);
    size_t at = nl.rfind('@');
    return at == std::string::npos ? nl : nl.substr(at + 1);
}
// The saved playlists for the Playlists screen: what they are called, what type and where (the host only - never a login).
inline std::vector<Json> playlist_rows(Settings& settings) {
    PlaylistStore store(settings);
    const Json* active = store.active();
    std::vector<Json> out;
    for (const auto& p : store.playlists()) {
        std::string kind = py_str(or_(p.get("kind"), Json("xtream")));
        std::string server = py_str(or_(p.get("server"), Json("")));
        std::string where = netloc_host(server);
        if (where.empty()) {
            size_t sl = server.rfind('/');
            where = sl == std::string::npos ? server : server.substr(sl + 1);
        }
        std::string pid = py_str(or_(p.get("id"), Json("")));
        Json r = Json::object();
        r.set("id", pid);
        r.set("name", py_str(or_(p.get("name"), Json(where.empty() ? pid : where))));
        r.set("kind", kind);
        r.set("kindName", kind_short(kind));
        r.set("where", where);
        r.set("active", Json(active && py_eq(active->get("id"), Json(pid))));
        out.push_back(r);
    }
    return out;
}
// Forget a saved playlist (its favourites and history are left alone); returns the id of the one now active, "" when none are
// left.
inline std::string remove_playlist(Settings& settings, const std::string& pid) {
    PlaylistStore store(settings);
    store.remove(pid);
    if (store.playlists().empty())
        for (const char* legacy : {"server", "username", "password"})
            settings.remove(legacy);  // else dopeIPTV rebuilds a "Default" one from them
    settings.sync();
    const Json* now = store.active();
    return now ? py_str(now->get("id")) : "";
}
inline Json fields_of(const Json& pl, std::initializer_list<const char*> keys) {
    Json f = Json::object();
    for (const char* k : keys)
        f.set(k, or_(pl.get(k), Json("")).is_string() || pl.has(k) ? (pl.has(k) ? pl.get(k) : Json("")) : Json(""));
    return f;
}
// Change a saved playlist's details in place (same id, so its favourites and history stay with it; Nerd options are kept).
inline Json update_playlist(Settings& settings, const std::string& pid, const Json& pl) {
    PlaylistStore store(settings);
    if (!store.get(pid)) throw SourceError("That playlist is gone.");
    store.update(pid, fields_of(pl, {"name", "kind", "server", "username", "password", "mac", "epg_url", "refresh"}));
    settings.sync();
    const Json* g = store.get(pid);
    return g ? *g : Json::object();
}
inline bool activate_playlist(Settings& settings, const std::string& pid) {
    PlaylistStore store(settings);
    if (!store.get(pid)) return false;
    store.set_active(pid);
    settings.sync();
    return true;
}
// Keep `pl` with dopeIPTV's own playlists (so the desktop app sees it too), make it the active one and write the file now.
inline Json save_playlist(Settings& settings, const Json& pl) {
    PlaylistStore store(settings);
    for (const auto& old : store.playlists()) {  // the same login again: reuse it
        bool same = true;
        for (const char* k : {"kind", "server", "username", "mac"})
            if (!py_eq(or_(old.get(k), Json("")), or_(pl.get(k), Json("")))) same = false;
        if (same) {
            std::string id = py_str(old.get("id"));
            store.update(id, fields_of(pl, {"password", "name", "epg_url", "refresh"}));
            store.set_active(id);
            settings.sync();
            const Json* g = store.get(id);
            return g ? *g : old;
        }
    }
    Json saved = store.add(pl);
    store.set_active(py_str(saved.get("id")));
    settings.sync();
    return saved;
}

// A provider now and then leaves one small request hanging (the client would wait a minute for it). Ask again after `read_to`
// seconds, up to `tries` times: a second go usually answers at once. A request for a whole list (no category) is left with its
// long wait.
class PatientHttp : public HttpTransport {
public:
    std::function<void(const std::string&)> log;
    PatientHttp(HttpTransport& inner, int tries = 3, double read_to = 15.0) : inner_(inner), tries_(tries), read_to_(read_to) {}
    HttpResponse send(const HttpRequest& r) override { return inner_.send(r); }
    HttpResponse get(const std::string& url, const Params& params, double ct, double rt) override {
        std::string action, category;
        for (auto& kv : params) {
            if (kv.first == "action") action = kv.second;
            if (kv.first == "category_id") category = kv.second;
        }
        bool small = url.find("player_api.php") != std::string::npos && (action != "get_live_streams" || !category.empty());
        if (!small) return inner_.get(url, params, ct, rt);
        for (int n = 1; n <= tries_; n++) {
            try {
                return inner_.get(url, params, 8, read_to_);
            } catch (const NetError& e) {
                if (!e.down() || n == tries_) throw;
                if (log)
                    log("provider slow (" + (action.empty() ? std::string("sign-in") : action) + ": " + e.kind +
                        "); asking again (" + std::to_string(n + 1) + " of " + std::to_string(tries_) + ")");
            }
        }
        throw NetError("Timeout", "unreachable");
    }
    void apply_session(const std::string& ua, const Params& h, const std::string& proxy) override {
        inner_.apply_session(ua, h, proxy);
    }

private:
    HttpTransport& inner_;
    int tries_;
    double read_to_;
};

}  // namespace arm
