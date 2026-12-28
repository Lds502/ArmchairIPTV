// The network seam: what the provider clients need from an HTTP stack, and the errors they pass on. The application
// supplies a real transport (Qt Network, see qt/qt_http.h); tests supply a fake one.
#pragma once
#include <cctype>
#include <cstdio>
#include <functional>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace arm {

struct HttpResponse {
    int status = 200;
    std::string body;          // the bytes as they came
    std::string content_type;  // the Content-Type header, "" when none
    std::string encoding;      // the declared charset, lower case ("" when the server named none)
    std::map<std::string, std::string>
        headers;  // reply headers, names in lower case (only those the clients read: www-authenticate)
    std::string header(const std::string& lower_name) const {
        auto it = headers.find(lower_name);
        return it == headers.end() ? "" : it->second;
    }
};

// requests.RequestException and its kinds: "Timeout", "ConnectionError", "HTTPError" or "RequestException".
struct NetError : std::runtime_error {
    std::string kind;
    int status = 0;  // the reply's status, for an HTTPError
    NetError(std::string k, const std::string& msg, int st = 0) : std::runtime_error(msg), kind(std::move(k)), status(st) {}
    bool down() const { return kind == "Timeout" || kind == "ConnectionError"; }  // the server could not be reached
};
// A reply that was not JSON (a ValueError: not a network failure, so no stale copy stands in for it).
struct ParseError : std::runtime_error {
    using std::runtime_error::runtime_error;
};
// LocalizedError: a message key the interface translates.
struct LocalizedError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

using Params = std::vector<std::pair<std::string, std::string>>;

// urllib.parse.urlencode (quote_plus): letters, digits and _.-~ stay; a space is "+"; the rest is %XX of its UTF-8 bytes.
inline std::string form_encode(const Params& params) {
    auto quote = [](const std::string& s) {
        std::string o;
        for (unsigned char c : s) {
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-' ||
                c == '~')
                o += static_cast<char>(c);
            else if (c == ' ')
                o += '+';
            else {
                char b[4];
                std::snprintf(b, sizeof b, "%%%02X", c);
                o += b;
            }
        }
        return o;
    };
    std::string out;
    for (const auto& kv : params) {
        if (!out.empty()) out += '&';
        out += quote(kv.first) + "=" + quote(kv.second);
    }
    return out;
}

// requests' get_encoding_from_headers: the charset named in Content-Type; "iso-8859-1" for a text/* type without one; "utf-8" for
// JSON; else "".
inline std::string encoding_from_content_type(std::string ct) {
    for (auto& c : ct) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    size_t semi = ct.find(';');
    std::string type = ct.substr(0, semi);
    while (!type.empty() && type.back() == ' ') type.pop_back();
    while (!type.empty() && type.front() == ' ') type.erase(type.begin());
    if (semi != std::string::npos) {
        size_t p = ct.find("charset", semi);
        if (p != std::string::npos) {
            size_t eq = ct.find('=', p);
            if (eq != std::string::npos) {
                std::string v = ct.substr(eq + 1);
                size_t end = v.find(';');
                if (end != std::string::npos) v.resize(end);
                std::string t;
                for (char c : v)
                    if (c != ' ' && c != '"' && c != '\'') t += c;
                if (!t.empty()) return t;
            }
        }
    }
    if (type.empty()) return "";
    if (type.compare(0, 5, "text/") == 0) return "iso-8859-1";
    if (type == "application/json") return "utf-8";
    return "";
}

// A login for one request: "basic" or "digest" (the box asked for it); the transport answers the server's challenge with it.
struct AuthSpec {
    std::string kind, user, pass;
    bool on() const { return !kind.empty(); }
};
struct HttpRequest {
    std::string method = "GET";  // "GET" or "POST"
    std::string url;
    Params params;   // the query string
    Params form;     // a POST's form fields
    Params headers;  // headers for this request alone (Referer, Cookie, Authorization ...)
    AuthSpec auth;
    double connect_timeout = 10, read_timeout = 30;
    // A big download's progress: bytes so far and the total the server announced (0 when it did not). Called from the transport's
    // thread as the body arrives; the reply is still returned whole at the end.
    std::function<void(long long got, long long total)> on_data;
    // Stop reading once more than this many bytes have arrived (0: no limit); the reply holds what came, which is then over the
    // limit. With 0 the transport throws NetError past MAX_BODY.
    long long max_bytes = 0;
    // For a download too big to hold: when set, the body is handed to this as it arrives (it returns false to stop, which fails the
    // call) and the reply's body stays empty. Called from the transport's thread.
    std::function<bool(const char* data, size_t size)> on_chunk;
    static constexpr long long MAX_BODY = 512LL << 20;
};

struct HttpTransport {
    virtual ~HttpTransport() = default;
    // Ends the calls under way with NetError("Cancelled") and refuses later ones.
    virtual void cancel() {}
    // The general call (POST, a login, the reply's headers). The default does what get() can: a plain GET.
    virtual HttpResponse send(const HttpRequest& r) {
        if (r.method != "GET" || r.auth.on()) throw NetError("RequestException", "this transport cannot send that request");
        return get(r.url, r.params, r.connect_timeout, r.read_timeout);
    }
    // GET url with the query parameters; throws NetError on a failure to get any reply. A reply with any status comes back as it
    // is.
    virtual HttpResponse get(const std::string& url, const Params& params, double connect_timeout, double read_timeout) = 0;
    // What the Nerd page sets on a provider's session: a user agent (when not empty), extra headers (name, value; replacing the
    // same name), and a proxy address (when not empty; used for both http and https).
    virtual void apply_session(const std::string& user_agent, const Params& headers, const std::string& proxy) {
        (void)user_agent;
        (void)headers;
        (void)proxy;
    }
};

}  // namespace arm
