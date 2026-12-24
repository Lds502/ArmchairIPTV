// The boxes and servers on the home network behind the provider interface (providers/boxes.py BoxClient, tvheadend.py,
// enigma2.py, hdhomerun.py): the calls, the login, the catalogue kept when a refresh fails. The rows and addresses are built by
// box_logic.h.
#pragma once
#include <mutex>
#include "clients.h"
#include "xml.h"

namespace arm {

using Tr = std::function<std::string(const std::string& key, const std::map<std::string, std::string>& vars)>;

class BoxClient : public OfflineClient {
public:
    static constexpr double RETRY_SECS = 60.0;
    static constexpr const char* RECORDINGS = "box-recordings";
    static constexpr const char* USER_AGENT = "dopeIPTV/1.0";
    std::string server;
    std::string username, password;
    Json options = Json::object();
    Json box_info = Json::object();
    Logger log = [](const std::string&, const std::string&) {};
    Tr tr = [](const std::string& k, const std::map<std::string, std::string>&) { return k; };
    std::function<double()> mono = [] {
        using namespace std::chrono;
        return duration_cast<duration<double>>(steady_clock::now().time_since_epoch()).count();
    };

    BoxClient(HttpTransport& http, const std::string& srv, const std::string& user, const std::string& pass, const Json& opts,
              int default_port, std::string log_name, std::string kind)
        : server(normalize_server(srv, default_port)), username(py_strip(user)), password(pass), http_(http),
          log_name_(std::move(log_name)), kind_(std::move(kind)) {
        if (opts.is_object()) options = opts;
    }

    BoxAddress address() const {
        BoxAddress a;
        a.server = server;
        a.user = username;
        a.password = password;
        a.options.opts = options;
        return a;
    }
    std::string url(const std::string& path) const { return address().url(path); }
    std::string login_url(const std::string& u) const { return address().login(u); }
    std::string server_address() const override { return server; }

    // ---- requests ---------------------------------------------------------------------------------------------------
    HttpResponse get(const std::string& path, const Params& params = {},
                     std::optional<std::pair<double, double>> timeout = std::nullopt, bool absolute = false) {
        std::string u = absolute ? path : url(path);
        HttpRequest rq = request("GET", u, params, {}, timeout);
        HttpResponse r = http_.send(rq);
        if (r.status == 401) {
            if (username.empty()) throw LocalizedError("err_box_login_needed");
            if (!auth_.on()) {
                set_auth(r);
                rq.auth = auth_;
                r = http_.send(rq);
            }
            if (r.status == 401) {
                auth_ = AuthSpec{};
                throw LocalizedError("err_wrong_login");
            }
        }
        raise_for_status(r);
        return r;
    }
    HttpResponse post(const std::string& path, const Params& form,
                      std::optional<std::pair<double, double>> timeout = std::nullopt) {
        HttpRequest rq = request("POST", url(path), {}, form, timeout);
        HttpResponse r = http_.send(rq);
        if (r.status == 401 && !username.empty() && !auth_.on()) {
            set_auth(r);
            rq.auth = auth_;
            r = http_.send(rq);
        }
        if (r.status == 401) throw LocalizedError(!username.empty() ? "err_wrong_login" : "err_box_login_needed");
        raise_for_status(r);
        return r;
    }
    XmlNode get_xml(const std::string& path, const Params& params = {},
                    std::optional<std::pair<double, double>> timeout = std::nullopt) {
        return parse_xml(get(path, params, timeout).body);
    }
    Json get_json(const std::string& path, const Params& params = {},
                  std::optional<std::pair<double, double>> timeout = std::nullopt, bool absolute = false) {
        HttpResponse r = get(path, params, timeout, absolute);
        auto j = reply_json(r);
        if (!j) throw LocalizedError("err_unexpected_response");
        return *j;
    }

    // ---- the catalogue ----------------------------------------------------------------------------------------------
    Json authenticate() override {
        if (server.empty()) throw LocalizedError("err_box_not_found");
        try {
            box_info = probe();
        } catch (const LocalizedError&) {
            throw;
        } catch (const NetError& e) {
            if (e.kind == "HTTPError" && (e.status == 404 || e.status == 405 || e.status == 501))
                throw LocalizedError("err_box_not_found");
            throw;
        } catch (const ParseError&) {
            throw LocalizedError("err_box_not_found");
        }
        std::vector<Json> channels, recordings;
        load(channels, recordings);
        if (channels.empty()) throw LocalizedError("err_box_no_channels");
        take(channels, recordings);
        loaded_ = true;
        stale_ = false;
        Json ok = Json::object(), ui = Json::object();
        ui.set("auth", 1);
        ok.set("user_info", ui);
        return ok;
    }
    void clear_list_cache() override {
        stale_ = true;
        failed_at_ = 0.0;
    }
    Json account_info() override { return box_info; }
    Json live_categories() override {
        ensure();
        Json out = Json::array();
        std::vector<std::string> seen;
        for (const auto& r : rows_) {
            std::string c = r.get_string("category_id");
            bool have = false;
            for (auto& s : seen)
                if (s == c) have = true;
            if (have) continue;
            seen.push_back(c);
            Json o = Json::object();
            o.set("category_id", c);
            o.set("category_name", c);
            out.push(o);
        }
        return out;
    }
    Json live_streams(const Json& category) override {
        ensure();
        Json out = Json::array();
        if (category.is_null()) {
            for (const auto& r : by_id_) out.push(r);
            return out;
        }
        for (const auto& r : rows_)
            if (py_eq(r.get("category_id"), category)) out.push(r);
        return out;
    }
    bool link_ready() const { return loaded_ || (failed_at_ != 0.0 && mono() - failed_at_ < RETRY_SECS); }
    std::string live_url(const Json& id, const std::string&) override {
        ensure(false);
        const Json* r = channel(id);
        return r ? py_str(or_(r->get("_url"), Json(""))) : "";
    }
    Json vod_categories() override {
        ensure();
        Json out = Json::array();
        if (!recs_.empty()) {
            Json o = Json::object();
            o.set("category_id", RECORDINGS);
            o.set("category_name", tr("box_recordings", {}));
            out.push(o);
        }
        return out;
    }
    Json vod_streams(const Json& category) override {
        ensure();
        Json out = Json::array();
        if (category.is_null() || py_eq(category, Json(RECORDINGS)))
            for (const auto& r : recs_) out.push(r);
        return out;
    }
    Json vod_info(const Json& id) override {
        const Json* row = rec(id);
        if (!row) return Json::object();
        Json info = row->get("_info");
        info.set("name", row->get("name"));
        info.set("movie_image", row->get("stream_icon"));
        info.set("cover_big", row->get("stream_icon"));
        info.set("rating", "");
        Json data = Json::object();
        for (const char* k : {"stream_id", "name", "added", "category_id", "container_extension", "custom_sid", "direct_source"})
            data.set(k, row->get(k));
        Json out = Json::object();
        out.set("info", info);
        out.set("movie_data", data);
        return out;
    }
    std::string vod_url(const Json& id, const Json&) override {
        ensure(false);
        const Json* row = rec(id);
        return row ? py_str(or_(row->get("_url"), Json(""))) : "";
    }

    // The box's programme guide as XMLTV for the guide: empty when it has none to give.
    std::string own_guide(std::function<void(int)> progress = nullptr) {
        ensure(false);
        if (by_id_.empty()) return "";
        return guide(progress);
    }
    std::string xmltv() override { return own_guide(); }
    void prepare_guide() { ensure(); }
    std::vector<std::pair<std::string, std::string>> guide_channels() const { return arm::guide_channels(by_id_); }

    virtual ~BoxClient() = default;

protected:
    HttpTransport& http_;
    std::string log_name_, kind_;
    AuthSpec auth_;
    std::vector<Json> rows_, by_id_, recs_;
    bool loaded_ = false, stale_ = false;
    double failed_at_ = 0.0;
    std::recursive_mutex load_lock_;

    virtual Json probe() = 0;
    virtual void load(std::vector<Json>& channels, std::vector<Json>& recordings) = 0;
    virtual std::string guide(std::function<void(int)>) { return ""; }
    virtual void take(const std::vector<Json>& channels, const std::vector<Json>& recordings) {
        BoxCatalogue c = box_take(channels, recordings, tr("box_channels", {}));
        rows_ = c.rows;
        by_id_ = c.by_id;
        recs_ = c.recs;
    }

    std::string say_name(const std::string& n) const { return log_name_ + ": " + n; }
    bool opt_flag(const std::string& k, bool d) const { return address().options.flag(k, d); }
    Json opt(const std::string& k, const Json& d) const { return address().options.opt(k, d); }
    long long opt_int(const std::string& k, long long d) const { return address().options.num(k, d); }
    Json rows_of(const Json& js, const char* key) const { return js.is_object() ? js.get(key) : Json(); }

    const Json* channel(const Json& id) const {
        auto n = py_int(id);
        if (!n) return nullptr;
        for (const auto& r : by_id_)
            if (r.get("stream_id").integer() == *n) return &r;
        return nullptr;
    }
    const Json* rec(const Json& id) const {
        auto n = py_int(id);
        if (!n) return nullptr;
        for (const auto& r : recs_)
            if (r.get("stream_id").integer() == *n) return &r;
        return nullptr;
    }
    static std::pair<double, double> T(double a, double b) { return {a, b}; }

private:
    HttpRequest request(const char* method, const std::string& u, const Params& params, const Params& form,
                        std::optional<std::pair<double, double>> timeout) const {
        HttpRequest rq;
        rq.method = method;
        rq.url = u;
        rq.params = params;
        rq.form = form;
        rq.auth = auth_;
        rq.connect_timeout = timeout ? timeout->first : 6.0;
        rq.read_timeout = timeout ? timeout->second : 30.0;
        return rq;
    }
    void set_auth(const HttpResponse& r) {
        std::string challenge = r.header("www-authenticate");
        for (auto& c : challenge) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        auth_.kind = challenge.find("digest") != std::string::npos ? "digest" : "basic";
        auth_.user = username;
        auth_.pass = password;
    }
    static void raise_for_status(const HttpResponse& r) {
        if (r.status >= 400 && r.status < 600) throw NetError("HTTPError", std::to_string(r.status) + " Error", r.status);
    }
    double mono_now() const { return mono(); }

    void ensure(bool refresh = true) {
        if (loaded_ && (!stale_ || !refresh)) return;
        std::lock_guard<std::recursive_mutex> g(load_lock_);
        if (loaded_ && (!stale_ || !refresh)) return;
        if (failed_at_ != 0.0 && mono() - failed_at_ < RETRY_SECS) return;
        try {
            authenticate();
            failed_at_ = 0.0;
        } catch (const std::exception& e) {
            failed_at_ = mono();
            log("warning", say_name("loading the channels failed - ") + e.what());
        }
    }
};

// ---- Tvheadend
// -------------------------------------------------------------------------------------------------------------------
class TvheadendClient : public BoxClient {
public:
    TvheadendClient(HttpTransport& http, const std::string& srv, const std::string& user, const std::string& pass,
                    const Json& opts)
        : BoxClient(http, srv, user, pass, opts, 9981, "tvheadend", "Tvheadend") {}

    // A DVR entry on the server (its own padding and profile apply): (done, the new entry's id).
    std::pair<bool, std::string> add_timer(const Json& stream_id, double start, double stop, const std::string& title,
                                           const std::string& description = "") {
        const Json* row = channel(stream_id);
        if (!row) return {false, ""};
        Json conf = Json::object(), t = Json::object();
        conf.set("start", static_cast<int64_t>(start));
        conf.set("stop", static_cast<int64_t>(stop));
        conf.set("channel", row->get("_key"));
        t.set("eng", title.empty() ? "dopeIPTV" : title);
        conf.set("title", t);
        conf.set("comment", "dopeIPTV");
        if (!description.empty()) {
            Json d = Json::object();
            d.set("eng", description);
            conf.set("description", d);
        }
        HttpResponse r = post("/api/dvr/entry/create", {{"conf", conf.dump()}});
        auto js = reply_json(r);
        if (!js) throw ParseError("not JSON");
        std::string uuid = js->is_object() && js->get("uuid").truthy() ? py_str(js->get("uuid")) : "";
        return {!uuid.empty(), uuid};
    }

protected:
    Json probe() override {
        Json info = get_json("/api/serverinfo");
        if (!info.is_object() || !info.has("sw_version")) throw ParseError("not a Tvheadend server");
        std::string version = py_str(or_(info.get("sw_version"), Json("")));
        std::string name = py_strip(py_str(or_(info.get("name"), Json("Tvheadend"))) + " " + version);
        Json caps = Json::array(), c = or_(info.get("capabilities"), Json::array());
        if (c.is_array())
            caps = c;
        else if (c.is_string())
            for (char32_t ch : to_cps(c.str())) caps.push(Json(from_cps({ch})));
        else if (c.is_object())
            for (const auto& kv : c.members()) caps.push(Json(kv.first));
        else
            throw std::runtime_error("TypeError: not iterable");
        Json o = Json::object();
        o.set("kind", "tvheadend");
        o.set("name", name);
        o.set("version", version);
        o.set("api", info.get("api_version"));
        o.set("capabilities", caps);
        return o;
    }
    void load(std::vector<Json>& channels_out, std::vector<Json>& recordings_out) override {
        std::vector<Json> tags;
        try {
            tags = entries("/api/channeltag/grid");
        } catch (const std::exception& e) {
            log("info", "tvheadend: no channel tags (" + std::string(e.what()) + ")");
        }
        std::vector<Json> channels = entries("/api/channel/grid", {{"sort", "number"}, {"dir", "ASC"}});
        channels_out = tvh_rows(address(), tags, channels, tr("box_all_channels", {}));
        recordings_out.clear();
        if (opt_flag("recordings", true)) recordings_out = recordings();
    }
    std::string guide(std::function<void(int)> progress) override {
        std::string data = get("/xmltv/channels", {}, T(6.0, 300.0)).body;
        if (progress) progress(99);
        return data.substr(0, 4096).find("<tv") != std::string::npos ? data : "";
    }

private:
    std::vector<Json> entries(const std::string& path, const Params& extra = {}) {
        Params p = {{"limit", "999999"}, {"start", "0"}};
        for (const auto& kv : extra) {
            bool f = false;
            for (auto& q : p)
                if (q.first == kv.first) {
                    q.second = kv.second;
                    f = true;
                }
            if (!f) p.push_back(kv);
        }
        Json js = get_json(path, p, T(6.0, 90.0));
        Json rows = rows_of(js, "entries");
        std::vector<Json> out;
        if (rows.is_array())
            for (const auto& r : rows.items())
                if (r.is_object()) out.push_back(r);
        return out;
    }
    std::vector<Json> recordings() {
        std::vector<Json> es;
        try {
            es = entries("/api/dvr/entry/grid_finished");
        } catch (const std::exception& e) {
            log("info", "tvheadend: no recordings (" + std::string(e.what()) + ")");
            return {};
        }
        return tvh_recordings(address(), es);
    }
};

// ---- Enigma2
// -------------------------------------------------------------------------------------------------------------------
class Enigma2Client : public BoxClient {
public:
    static constexpr const char* TV_BOUQUETS = "1:7:1:0:0:0:0:0:0:0:FROM BOUQUET \"bouquets.tv\" ORDER BY bouquet";
    static constexpr const char* RADIO_BOUQUETS = "1:7:2:0:0:0:0:0:0:0:FROM BOUQUET \"bouquets.radio\" ORDER BY bouquet";
    Enigma2Client(HttpTransport& http, const std::string& srv, const std::string& user, const std::string& pass, const Json& opts)
        : BoxClient(http, srv, user, pass, opts, 80, "enigma2", "Enigma2") {}

    bool openwebif() const { return box_info.get("openwebif").truthy(); }

    // Switch the box's own picture to this channel.
    bool zap(const Json& stream_id) {
        std::string sref = sref_of(stream_id);
        if (sref.empty()) return false;
        XmlNode root = get_xml("/web/zap", {{"sRef", sref}});
        return py_lower(child_text(root, "e2state")) == "true";
    }
    // /web/powerstate: 0 toggle standby, 4 wake up, 5 standby, 1 deep standby, 2 reboot, 3 restart enigma2.
    bool power(int state) { return get_xml("/web/powerstate", {{"newstate", std::to_string(state)}}).tag == "e2powerstate"; }
    // A recording timer on the box: (done, what the box said).
    std::pair<bool, std::string> add_timer(const Json& stream_id, double start, double stop, const std::string& title,
                                           const std::string& description = "") {
        std::string sref = sref_of(stream_id);
        if (sref.empty()) return {false, ""};
        XmlNode root = get_xml("/web/timeradd", {{"sRef", sref},
                                                 {"begin", std::to_string(static_cast<long long>(start))},
                                                 {"end", std::to_string(static_cast<long long>(stop))},
                                                 {"name", title.empty() ? "dopeIPTV" : title},
                                                 {"description", description},
                                                 {"justplay", "0"},
                                                 {"afterevent", "3"},
                                                 {"repeated", "0"}});
        return {py_lower(child_text(root, "e2state")) == "true", child_text(root, "e2statetext")};
    }

protected:
    using Services = std::vector<std::pair<std::string, std::string>>;
    struct Bouquet {
        std::string ref, name;
        Services items;
    };

    Json probe() override {
        XmlNode root = get_xml("/web/about");
        const XmlNode* about = root.tag != "e2about" ? root.find("e2about") : &root;
        if ((root.tag != "e2abouts" && root.tag != "e2about") || !about) throw ParseError("not an Enigma2 web interface");
        std::string webif = child_text(*about, "e2webifversion"), model = child_text(*about, "e2model");
        std::string image;
        for (const std::string& x : {child_text(*about, "e2distroversion"), child_text(*about, "e2imageversion")})
            if (!x.empty()) image += (image.empty() ? "" : " ") + x;
        std::string lw = py_lower(webif);
        bool owif = lw.find("owif") != std::string::npos || lw.find("openwebif") != std::string::npos;
        Json tuners = Json::array();
        for (const XmlNode* n : about->iter("e2nim")) {
            std::string t = child_text(*n, "name");
            if (!t.empty()) tuners.push(Json(t));
        }
        std::string name;
        for (const std::string& x : {model, image.empty() ? std::string() : "(" + image + ")"})
            if (!x.empty()) name += (name.empty() ? "" : " ") + x;
        Json o = Json::object();
        o.set("kind", "enigma2");
        o.set("name", name);
        o.set("model", model);
        o.set("image", image);
        o.set("webif", webif);
        o.set("openwebif", owif);
        o.set("enigma", child_text(*about, "e2enigmaversion"));
        o.set("tuners", tuners);
        return o;
    }
    void load(std::vector<Json>& channels_out, std::vector<Json>& recordings_out) override {
        std::vector<Json> rows;
        std::vector<bool> kinds = {false};
        if (opt_flag("radio", true)) kinds.push_back(true);
        for (bool radio : kinds) {
            std::vector<Bouquet> bouquets;
            try {
                bouquets = bouquets_of(radio);
            } catch (const std::exception&) {
                if (radio) continue;
                throw;
            }
            for (const auto& b : bouquets) {
                std::string label = clean_text(Json(b.name));
                if (label.empty()) label = tr("box_channels", {});
                if (radio) label = tr("box_radio", {{"name", label}});
                e2_channel_rows(address(), openwebif(), b.items, label, 1, rows, b.ref,
                                [this](const std::string& s) { return services(s); });
            }
        }
        channels_out = rows;
        recordings_out.clear();
        if (opt_flag("recordings", true)) recordings_out = recordings();
    }
    void take(const std::vector<Json>& channels, const std::vector<Json>& recordings) override {
        srefs_.clear();
        brefs_.clear();
        for (const auto& ch : channels) {
            if (ch.get("_sref").truthy()) {
                std::string s = py_str(ch.get("_sref"));
                bool f = false;
                for (auto& p : srefs_)
                    if (p.first == s) {
                        p.second = py_str(ch.get("key"));
                        f = true;
                    }
                if (!f) srefs_.push_back({s, py_str(ch.get("key"))});
            }
        }
        for (const auto& ch : channels) {
            if (!ch.get("_bref").truthy()) continue;
            std::string b = py_str(ch.get("_bref"));
            bool f = false;
            for (auto& x : brefs_)
                if (x == b) f = true;
            if (!f) brefs_.push_back(b);
        }
        BoxClient::take(channels, recordings);
    }
    std::string guide(std::function<void(int)> progress) override {
        auto chans = guide_channels();
        std::vector<std::string> wanted;
        for (auto& c : chans) wanted.push_back(c.first);
        std::vector<Json> events;
        bool done_multi = false;
        if (openwebif() && !brefs_.empty()) {
            try {
                for (size_t i = 0; i < brefs_.size(); i++) {
                    auto ev = events_of(get_xml("/web/epgmulti", {{"bRef", brefs_[i]}}, T(6.0, 120.0)));
                    events.insert(events.end(), ev.begin(), ev.end());
                    if (progress) progress(static_cast<int>(std::min<size_t>(99, (i + 1) * 100 / brefs_.size())));
                }
                done_multi = true;
            } catch (const std::exception& e) {
                log("info", std::string("enigma2: epgmulti failed (") + e.what() + ") - one channel at a time");
                events.clear();
            }
        }
        if (!done_multi) {
            std::vector<std::pair<std::string, std::string>> by_key;  // {key: sref}: the last sref of a key, in first-seen order
            for (auto& p : srefs_) {
                bool f = false;
                for (auto& q : by_key)
                    if (q.first == p.second) {
                        q.second = p.first;
                        f = true;
                    }
                if (!f) by_key.push_back({p.second, p.first});
            }
            for (size_t i = 0; i < by_key.size(); i++) {
                try {
                    auto ev = events_of(get_xml("/web/epgservice", {{"sRef", by_key[i].second}}, T(6.0, 30.0)));
                    events.insert(events.end(), ev.begin(), ev.end());
                } catch (const std::exception& e) {
                    log("debug", "enigma2: no guide for " + by_key[i].second + " (" + e.what() + ")");
                }
                if (progress) progress(static_cast<int>(std::min<size_t>(99, (i + 1) * 100 / by_key.size())));
            }
        }
        std::vector<Json> kept;
        for (const auto& e : events) {
            std::string c = e.get_string("channel");
            bool w = false;
            for (auto& x : wanted)
                if (x == c) w = true;
            if (w) kept.push_back(e);
        }
        log("info", "enigma2: " + std::to_string(kept.size()) + " programme(s) for " + std::to_string(wanted.size()) +
                        " channel(s) from the box");
        return kept.empty() ? "" : build_xmltv(chans, kept);
    }

private:
    std::vector<std::pair<std::string, std::string>> srefs_;  // sref -> key, in order
    std::vector<std::string> brefs_;

    Services services(const std::string& sref) {
        XmlNode root = get_xml("/web/getservices", {{"sRef", sref}});
        Services out;
        for (const XmlNode* s : root.iter("e2service"))
            out.push_back({child_text(*s, "e2servicereference"), child_text(*s, "e2servicename")});
        return out;
    }
    std::optional<std::vector<Bouquet>> all_services(bool radio) {
        XmlNode root;
        try {
            root = get_xml("/web/getallservices", radio ? Params{{"type", "radio"}} : Params{}, T(6.0, 90.0));
        } catch (const std::exception& e) {
            log("debug", std::string("enigma2: no getallservices (") + e.what() + ") - one bouquet at a time");
            return std::nullopt;
        }
        if (root.tag != "e2servicelistrecursive") return std::nullopt;
        std::vector<Bouquet> out;
        for (const XmlNode* b : root.findall("e2bouquet")) {
            Bouquet q;
            for (const XmlNode* s : b->iter("e2service"))
                q.items.push_back({child_text(*s, "e2servicereference"), child_text(*s, "e2servicename")});
            q.ref = child_text(*b, "e2servicereference");
            q.name = child_text(*b, "e2servicename");
            out.push_back(q);
        }
        return out;
    }
    std::vector<Bouquet> bouquets_of(bool radio) {
        if (openwebif()) {
            auto got = all_services(radio);
            if (got && !got->empty()) return *got;
        }
        std::vector<Bouquet> out;
        for (const auto& rn : services(radio ? RADIO_BOUQUETS : TV_BOUQUETS)) {
            if (rn.first.empty() || !is_bouquet(rn.first)) continue;
            out.push_back({rn.first, rn.second, services(rn.first)});
        }
        return out;
    }
    std::vector<Json> recordings() {
        XmlNode root;
        try {
            root = get_xml("/web/movielist", {}, T(6.0, 60.0));
        } catch (const std::exception& e) {
            log("info", std::string("enigma2: no recordings list (") + e.what() + ")");
            return {};
        }
        std::vector<Json> out;
        for (const XmlNode* m : root.iter("e2movie")) {
            Json f = Json::object();
            f.set("e2filename", child_text(*m, "e2filename"));
            f.set("e2servicereference", child_text(*m, "e2servicereference"));
            f.set("e2description", child_text(*m, "e2description", true));
            f.set("e2descriptionextended", child_text(*m, "e2descriptionextended", true));
            f.set("e2title", child_text(*m, "e2title"));
            f.set("e2servicename", child_text(*m, "e2servicename"));
            f.set("e2time", child_text(*m, "e2time"));
            f.set("e2length", child_text(*m, "e2length"));
            Json r = e2_recording(address(), f);
            if (!r.is_null()) out.push_back(r);
        }
        return out;
    }
    std::vector<Json> events_of(const XmlNode& root) {
        std::vector<Json> out;
        for (const XmlNode* ev : root.iter("e2event")) {
            long long start = e2_int(Json(child_text(*ev, "e2eventstart"))),
                      secs = e2_int(Json(child_text(*ev, "e2eventduration")));
            std::string title = child_text(*ev, "e2eventtitle"), sref = child_text(*ev, "e2eventservicereference");
            if (!(start && secs && !title.empty() && !sref.empty())) continue;
            std::string shortd = child_text(*ev, "e2eventdescription", true),
                        longd = child_text(*ev, "e2eventdescriptionextended", true);
            const XmlNode* genre = ev->find("e2eventgenre");
            Json e = Json::object();
            e.set("channel", ref_key(sref));
            e.set("start", static_cast<int64_t>(start));
            e.set("stop", static_cast<int64_t>(start + secs));
            e.set("title", title);
            e.set("subtitle", !longd.empty() && shortd != longd ? shortd : "");
            e.set("desc", !longd.empty() ? longd : shortd);
            e.set("category", genre ? clean_text(Json(genre->text ? *genre->text : std::string())) : "");
            out.push_back(e);
        }
        return out;
    }
    std::string sref_of(const Json& stream_id) {
        const Json* row = channel(stream_id);
        if (!row) return "";
        std::string key = row->get_string("_key");
        for (auto& p : srefs_)
            if (p.second == key) return p.first;
        return "";
    }
};

// ---- HDHomeRun and everything that speaks its HTTP API
// -------------------------------------------------------------------------------------
class HDHomeRunClient : public BoxClient {
public:
    static constexpr const char* GUIDE_API = "https://api.hdhomerun.com/api/guide.php";
    static constexpr int GUIDE_STEPS = 6;
    HDHomeRunClient(HttpTransport& http, const std::string& srv, const std::string& user, const std::string& pass,
                    const Json& opts)
        : BoxClient(http, srv, user, pass, opts, 80, "hdhomerun", "HDHomeRun") {}

protected:
    Json probe() override {
        Json d = get_json("/discover.json");
        if (!d.is_object() || !(d.get("DeviceID").truthy() || d.get("LineupURL").truthy())) throw ParseError("not an HDHomeRun");
        device_ = d;
        std::string name = clean_text(d.get("FriendlyName"));
        if (name.empty()) name = "HDHomeRun";
        std::string model = clean_text(d.get("ModelNumber"));
        Json o = Json::object();
        o.set("kind", "hdhomerun");
        o.set("name", model.empty() ? name : name + " (" + model + ")");
        o.set("model", model);
        o.set("device_id", py_str(or_(d.get("DeviceID"), Json(""))));
        auto n = py_int(or_(d.get("TunerCount"), Json(0)));
        if (!n) throw ParseError("invalid literal for int()");
        o.set("tuners", static_cast<int64_t>(*n));
        o.set("firmware", py_str(or_(d.get("FirmwareVersion"), Json(""))));
        return o;
    }
    void load(std::vector<Json>& channels_out, std::vector<Json>& recordings_out) override {
        Json js = get_json(lineup_url(), {}, T(6.0, 60.0), true);
        channels_out = hdhr_rows(address(), js, tr("box_channels", {}), tr("box_favorites", {}));
        recordings_out.clear();
    }
    std::string guide(std::function<void(int)> progress) override {
        std::string auth = py_str(or_(device_.get("DeviceAuth"), Json("")));
        if (auth.empty() || !opt_flag("cloud_guide", true)) return "";
        std::vector<Json> events;
        long long start = 0;
        for (int step = 0; step < GUIDE_STEPS; step++) {
            Params params = {{"DeviceAuth", auth}};
            if (start) params.push_back({"Start", std::to_string(start)});
            Json js;
            try {
                HttpRequest rq;
                rq.url = GUIDE_API;
                rq.params = params;
                rq.connect_timeout = 6;
                rq.read_timeout = 60;
                HttpResponse r = http_.send(rq);
                if (r.status >= 400 && r.status < 600) throw NetError("HTTPError", std::to_string(r.status) + " Error", r.status);
                auto j = reply_json(r);
                if (!j) throw ParseError("not JSON");
                js = *j;
            } catch (const std::exception& e) {
                log("info", "hdhomerun: guide step " + std::to_string(step) + " failed (" + e.what() + ")");
                break;
            }
            long long last = start;
            if (js.is_array())
                for (const auto& ch : js.items()) {
                    if (!ch.is_object()) throw std::runtime_error("AttributeError: get");
                    std::string number = py_str(or_(ch.get("GuideNumber"), Json("")));
                    Json guide_list = or_(ch.get("Guide"), Json::array());
                    if (!guide_list.is_array()) {
                        if (guide_list.is_object() || guide_list.is_string()) {
                            if (guide_list.is_string() ? !guide_list.str().empty() : guide_list.size() > 0)
                                throw std::runtime_error("AttributeError: get");
                            continue;
                        }
                        throw std::runtime_error("TypeError");
                    }
                    for (const auto& p : guide_list.items()) {
                        if (!p.is_object()) throw std::runtime_error("AttributeError: get");
                        long long s = int_of(p.get("StartTime")), t = int_of(p.get("EndTime"));
                        if (!(!number.empty() && s && t > s)) continue;
                        last = std::max(last, t);
                        Json e = Json::object();
                        e.set("channel", number);
                        e.set("start", static_cast<int64_t>(s));
                        e.set("stop", static_cast<int64_t>(t));
                        e.set("title", clean_text(p.get("Title")));
                        e.set("subtitle", clean_text(p.get("EpisodeTitle")));
                        e.set("desc", clean_text(p.get("Synopsis"), true));
                        e.set("category", join_filter(p.get("Filter")));
                        events.push_back(e);
                    }
                }
            if (progress) progress(std::min(99, (step + 1) * 100 / GUIDE_STEPS));
            if (last <= start) break;
            start = last;
        }
        return events.empty() ? "" : build_xmltv(guide_channels(), events);
    }

private:
    Json device_ = Json::object();
    static long long int_of(const Json& v) {  // int(x or 0)
        Json x = or_(v, Json(0));
        auto n = py_int(x);
        if (!n) throw ParseError("invalid literal for int()");
        return *n;
    }
    static std::string join_filter(const Json& f) {  // ", ".join(x or [])
        Json l = or_(f, Json::array());
        std::string out;
        if (l.is_array()) {
            bool first = true;
            for (const auto& x : l.items()) {
                if (!x.is_string()) throw std::runtime_error("TypeError: join");
                out += (first ? "" : ", ") + x.str();
                first = false;
            }
        } else if (l.is_string()) {
            bool first = true;
            for (char32_t c : to_cps(l.str())) {
                out += (first ? "" : ", ") + from_cps({c});
                first = false;
            }
        } else if (l.is_object()) {
            bool first = true;
            for (const auto& kv : l.members()) {
                out += (first ? "" : ", ") + kv.first;
                first = false;
            }
        } else
            throw std::runtime_error("TypeError: join");
        return out;
    }
    std::string lineup_url() {
        std::string url = py_str(or_(device_.get("LineupURL"), Json("")));
        if (starts_with(url, "http://") || starts_with(url, "https://")) {
            auto u = py_urlsplit(url);
            if (!u) throw ParseError("invalid URL");
            return this->url(u->path + (u->query.empty() ? "" : "?" + u->query));
        }
        return this->url("/lineup.json");
    }
};

}  // namespace arm
