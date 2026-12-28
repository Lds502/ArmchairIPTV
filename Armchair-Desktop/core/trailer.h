// Trailers through yt-dlp (armchair.py's _trailer_reason and _trailer_streams): why it said no, and the streams it found.
#pragma once
#include <string>
#include <vector>
#include "catalog_logic.h"
#include "json_value.h"

namespace arm {
namespace trailer {

inline std::string lower_ascii(std::string s) {
    for (auto& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    return s;
}
inline bool has(const std::string& t, const char* w) {
    return t.find(w) != std::string::npos;
}
inline bool any(const std::string& t, std::initializer_list<const char*> ws) {
    for (auto w : ws)
        if (has(t, w)) return true;
    return false;
}
inline std::string capitalise(const std::string& s) {
    std::string o = lower_ascii(s);
    if (!o.empty() && o[0] >= 'a' && o[0] <= 'z') o[0] = static_cast<char>(o[0] - 32);
    return o;
}

// Why yt-dlp could not get a trailer, in a short sentence for the screen.
inline std::string reason(const std::string& text, const std::string& login) {
    std::string t = lower_ascii(text);
    if (has(t, "sign in to confirm") || has(t, "not a bot"))
        return !login.empty() ? "YouTube refused it even with " + login + "'s login: sign into YouTube there first"
                              : "YouTube wants you signed in: choose a browser in Settings > Movies and Shows > YouTube sign-in";
    if (has(t, "cookies") &&
        (has(t, "could not") || has(t, "no such file") || has(t, "database") || has(t, "keyring") || has(t, "decrypt")))
        return "Could not read " + (login.empty() ? std::string("the browser") : login) +
               "'s YouTube login: is it installed and signed in?";
    if (has(t, "403") || has(t, "forbidden"))
        return !login.empty() ? "YouTube refused the trailer even with " + login + "'s login: sign into YouTube there first"
                              : "YouTube refused the trailer: try Settings > Movies and Shows > YouTube sign-in";
    if (has(t, "failed to recognize file format") || has(t, "unsupported url")) return "YouTube did not give a playable trailer";
    if (any(t, {"private video", "video unavailable", "has been removed", "no longer available", "not available"}))
        return "That trailer is no longer on YouTube";
    if (any(t, {"unable to download", "timed out", "temporary failure", "name resolution", "network", "connection"}))
        return "Could not reach YouTube";
    if (has(t, "no video") || has(t, "unsupported url")) return "No trailer was found";
    std::string last;
    size_t a = 0;
    std::string stripped;
    {
        size_t b = text.find_first_not_of(" \t\r\n\f\v"), e = text.find_last_not_of(" \t\r\n\f\v");
        if (b != std::string::npos) stripped = text.substr(b, e - b + 1);
    }
    while (a <= stripped.size() && !stripped.empty()) {
        size_t nl = stripped.find('\n', a);
        std::string line = stripped.substr(a, nl == std::string::npos ? std::string::npos : nl - a);
        if (line.find_first_not_of(" \t\r\f\v") != std::string::npos) last = line;
        if (nl == std::string::npos) break;
        a = nl + 1;
    }
    if (last.empty()) return "Trailer would not play";
    size_t p;
    while ((p = last.find("ERROR: ")) != std::string::npos) last.erase(p, 7);
    if (!last.empty() && last.back() == '\r') last.pop_back();
    return "Trailer would not play: " + cp_prefix(last, 110);
}

// yt-dlp's answer as JSON {"urls": [picture, sound?], "headers": {...}}, or "".
inline std::string streams(const std::string& out) {
    auto parsed = Json::parse(out);
    if (!parsed || !parsed->is_object()) return "";
    Json data = *parsed;
    const Json entries = data.get("entries");
    if (entries.truthy()) {
        if (!entries.is_array() || entries.size() == 0) return "";
        data = entries.at(0);
        if (!data.is_object()) return "";
    }
    Json fmts = data.get("requested_formats");
    if (!fmts.truthy()) {
        fmts = Json::array();
        fmts.push(data);
    }
    if (!fmts.is_array()) return "";
    Json urls = Json::array(), headers = Json::object();
    for (const auto& f : fmts.items()) {
        if (!f.is_object()) return "";
        const Json u = f.get("url");
        if (f.find("url") && u.is_string() && u.str().compare(0, 4, "http") == 0 && urls.size() < 2)
            urls.push(u);
        else if (f.find("url") && !u.is_string() && py_str(u).compare(0, 4, "http") == 0)
            return "";
    }
    for (const auto& f : fmts.items()) {
        Json h = f.get("http_headers");
        if (!h.truthy()) h = data.get("http_headers");
        if (!h.truthy()) h = Json::object();
        if (!h.is_object()) return "";
        for (const auto& kv : h.members()) headers.set(kv.first, kv.second);
    }
    if (urls.size() == 0) return "";
    Json o = Json::object();
    o.set("urls", urls);
    o.set("headers", headers);
    return o.dump();
}

}  // namespace trailer
}  // namespace arm
