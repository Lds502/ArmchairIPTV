// The HttpTransport the application uses: Qt Network. The caller (a worker) waits; the request itself runs on one network thread,
// so connections stay open and are used again.
#pragma once
#include <QAuthenticator>
#include <QHttp1Configuration>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QThread>
#include <QUrl>
#include <atomic>
#include <condition_variable>
#include <exception>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include "../core/http.h"
#include "../core/json_value.h"

namespace arm {

// A request under way: the worker waits on it, the network thread fills it in.
struct NetCall {
    QByteArray body;
    long long limit = 0;
    AuthSpec auth;
    std::function<bool(const char*, size_t)> sink;  // a streamed download: the body goes here, not into `body`
    bool sink_failed = false;
    bool capped = false, cancelled = false;  // capped: the caller asked for a limit and takes what came
    HttpResponse response;
    std::exception_ptr error;
    std::mutex m;
    std::condition_variable cv;
    bool done = false;

    void finish() {
        std::lock_guard<std::mutex> g(m);
        done = true;
        cv.notify_all();
    }
    void wait() {
        std::unique_lock<std::mutex> g(m);
        cv.wait(g, [this] { return done; });
    }
};

class NetThread {
public:
    // Never destroyed: a worker can still ask for it while the program ends.
    static NetThread& get() {
        static NetThread* t = new NetThread;
        return *t;
    }
    // Runs f on the network thread; false once that thread has stopped.
    bool run(std::function<void()> f) {
        std::lock_guard<std::mutex> g(gate_);
        return open_ && QMetaObject::invokeMethod(&home_, std::move(f), Qt::QueuedConnection);
    }
    // Ends every request under way and refuses later ones.
    static void stop() {
        NetThread& t = get();
        {
            std::lock_guard<std::mutex> g(t.gate_);
            if (!t.open_) return;
            t.open_ = false;
            QMetaObject::invokeMethod(
                &t.home_,
                [&t] {
                    t.abort(nullptr);
                    t.thread_.quit();
                },
                Qt::QueuedConnection);
        }
        t.thread_.wait();
    }

    // On the network thread only: the requests under way, and ending those of one manager (null: all).
    std::map<QNetworkReply*, NetCall*> calls;
    void abort(const QNetworkAccessManager* of) {
        std::vector<QNetworkReply*> ending;
        for (auto& c : calls)
            if (!of || c.first->manager() == of) ending.push_back(c.first);
        for (QNetworkReply* r : ending) {
            calls.at(r)->cancelled = true;
            r->abort();
        }
    }

private:
    NetThread() {
        home_.moveToThread(&thread_);
        thread_.setObjectName("network");
        thread_.start();
    }
    QThread thread_;
    QObject home_;
    std::mutex gate_;
    bool open_ = true;
};

class QtHttp : public HttpTransport {
public:
    ~QtHttp() override {
        NetThread::get().run([s = session_] { delete s->nam; });
    }
    void cancel() override {
        session_->cancelled = true;
        NetThread::get().run([s = session_] {
            if (s->nam) NetThread::get().abort(s->nam);
        });
    }

    // What the Nerd page sets on a provider's connection (make_client calls this): the user agent, extra headers (a header
    // replaces one of the same name, whatever its case, as requests does) and a proxy address (socks5://host:port, or
    // http://host:port; user:pass@ allowed).
    void apply_session(const std::string& user_agent, const Params& headers, const std::string& proxy) override {
        std::lock_guard<std::mutex> g(m_);
        if (!user_agent.empty()) user_agent_ = user_agent;
        for (const auto& h : headers) {
            auto same = [&](const std::string& a, const std::string& b) {
                if (a.size() != b.size()) return false;
                for (size_t i = 0; i < a.size(); i++)
                    if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
                        return false;
                return true;
            };
            if (same(h.first, "User-Agent")) {
                user_agent_ = h.second;
                continue;
            }
            bool done = false;
            for (auto& e : headers_)
                if (same(e.first, h.first)) {
                    e = h;
                    done = true;
                    break;
                }
            if (!done) headers_.push_back(h);
        }
        proxy_host_.clear();
        if (!proxy.empty()) {
            QUrl u(QString::fromStdString(proxy.find("://") == std::string::npos ? "http://" + proxy : proxy));
            proxy_host_ = u.host().toStdString();
            socks_ = u.scheme().startsWith("socks");
            proxy_port_ = u.port(socks_ ? 1080 : 8080);
            proxy_user_ = u.userName().toStdString();
            proxy_pass_ = u.password().toStdString();
        }
    }

    HttpResponse get(const std::string& url, const Params& params, double connect_timeout, double read_timeout) override {
        HttpRequest r;
        r.url = url;
        r.params = params;
        r.connect_timeout = connect_timeout;
        r.read_timeout = read_timeout;
        return send(r);
    }

    // GET or POST (a form), with a login the server's challenge is answered with (Basic is sent at once; Digest as Qt negotiates
    // it).
    HttpResponse send(const HttpRequest& rq) override {
        const std::string& url = rq.url;
        const Params& params = rq.params;
        double connect_timeout = rq.connect_timeout, read_timeout = rq.read_timeout;
        std::string full = url;
        if (!params.empty()) full += (url.find('?') == std::string::npos ? "?" : "&") + form_encode(params);
        std::string ua;
        std::vector<std::pair<std::string, std::string>> headers;
        std::string ph, pu, pp;
        int pport;
        bool socks;
        {
            std::lock_guard<std::mutex> g(m_);
            ua = user_agent_;
            headers = headers_;
            ph = proxy_host_;
            pport = proxy_port_;
            pu = proxy_user_;
            pp = proxy_pass_;
            socks = socks_;
        }

        QNetworkRequest req(QUrl::fromEncoded(QByteArray::fromStdString(full)));
        req.setHeader(QNetworkRequest::UserAgentHeader, QString::fromStdString(ua));
        for (const auto& h : headers) req.setRawHeader(QByteArray::fromStdString(h.first), QByteArray::fromStdString(h.second));
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setMaximumRedirectsAllowed(30);
        // Qt has one inactivity timeout; Python's (connect, read) pair becomes the longer of the two.
        req.setTransferTimeout(static_cast<int>(std::max(connect_timeout, read_timeout) * 1000));
        // That timeout also runs while a request waits for a free connection, so there is one for every worker.
        QHttp1Configuration http1;
        http1.setNumberOfConnectionsPerHost(32);
        req.setHttp1Configuration(http1);

        for (const auto& h : rq.headers)
            req.setRawHeader(QByteArray::fromStdString(h.first), QByteArray::fromStdString(h.second));
        if (rq.auth.kind == "basic")
            req.setRawHeader("Authorization", "Basic " + QByteArray::fromStdString(rq.auth.user + ":" + rq.auth.pass).toBase64());
        if (req.hasRawHeader("Cookie")) {  // the caller's own cookie, not mixed with the ones the server set
            req.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
            req.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
        }
        QByteArray form;
        if (rq.method == "POST") {
            req.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
            form = QByteArray::fromStdString(form_encode(rq.form));
        }
        QNetworkProxy proxy(QNetworkProxy::DefaultProxy);
        if (!ph.empty())
            proxy = QNetworkProxy(socks ? QNetworkProxy::Socks5Proxy : QNetworkProxy::HttpProxy, QString::fromStdString(ph),
                                  static_cast<quint16>(pport), QString::fromStdString(pu), QString::fromStdString(pp));

        NetCall call;
        call.capped = rq.max_bytes > 0;
        call.limit = call.capped ? rq.max_bytes : HttpRequest::MAX_BODY;
        call.auth = rq.auth;
        call.sink = rq.on_chunk;
        if (session_->cancelled || !NetThread::get().run([&] { start(*session_, call, rq, req, form, proxy); }))
            throw NetError("Cancelled", "the connection is closed");
        call.wait();
        if (call.error) std::rethrow_exception(call.error);
        return std::move(call.response);
    }

private:
    struct Session {
        QNetworkAccessManager* nam = nullptr;  // made, used and deleted on the network thread
        std::atomic<bool> cancelled{false};
    };

    static void start(Session& s, NetCall& call, const HttpRequest& rq, const QNetworkRequest& req, const QByteArray& form,
                      const QNetworkProxy& proxy) {
        if (s.cancelled) {
            call.error = std::make_exception_ptr(NetError("Cancelled", "the connection is closed"));
            call.finish();
            return;
        }
        auto& calls = NetThread::get().calls;
        if (!s.nam) {
            s.nam = new QNetworkAccessManager;
            QObject::connect(s.nam, &QNetworkAccessManager::authenticationRequired, s.nam,
                             [&calls](QNetworkReply* reply, QAuthenticator* a) {
                                 auto it = calls.find(reply);
                                 if (it == calls.end() || !it->second->auth.on()) return;
                                 a->setUser(QString::fromStdString(it->second->auth.user));
                                 a->setPassword(QString::fromStdString(it->second->auth.pass));
                             });
        }
        if (s.nam->proxy() != proxy) s.nam->setProxy(proxy);
        QNetworkReply* reply = rq.method == "POST" ? s.nam->post(req, form) : s.nam->get(req);
        calls[reply] = &call;
        if (rq.on_data)
            QObject::connect(reply, &QNetworkReply::downloadProgress, reply,
                             [&rq](qint64 got, qint64 total) { rq.on_data(got, total > 0 ? total : 0); });
        QObject::connect(reply, &QNetworkReply::readyRead, reply, [reply, &call] {
            if (call.sink) {
                const QByteArray b = reply->readAll();
                if (!b.isEmpty() && !call.sink(b.constData(), static_cast<size_t>(b.size()))) {
                    call.sink_failed = true;
                    reply->abort();
                }
                return;
            }
            call.body += reply->readAll();
            if (call.body.size() > call.limit) reply->abort();
        });
        QObject::connect(reply, &QNetworkReply::finished, reply, [reply, &call, &calls] {
            calls.erase(reply);
            reply->disconnect();
            reply->deleteLater();
            try {
                call.response = response_of(*reply, call);
            } catch (...) {
                call.error = std::current_exception();
            }
            call.finish();
        });
    }

    static HttpResponse response_of(QNetworkReply& reply, NetCall& call) {
        if (call.cancelled) throw NetError("Cancelled", "the connection is closed");
        const QVariant st = reply.attribute(QNetworkRequest::HttpStatusCodeAttribute);
        if (!st.isValid()) throw_failure(reply);  // no HTTP reply at all
        HttpResponse r;
        r.status = st.toInt();
        if (call.sink) {  // streamed: whatever is left goes to the sink, and a cut-off download is a failure
            if (reply.isOpen() && !call.sink_failed) {
                const QByteArray b = reply.readAll();
                if (!b.isEmpty() && !call.sink(b.constData(), static_cast<size_t>(b.size()))) call.sink_failed = true;
            }
            if (call.sink_failed) throw NetError("RequestException", "the download could not be read");
            if (reply.error() != QNetworkReply::NoError && r.status >= 200 && r.status < 300) {
                if (reply.error() == QNetworkReply::OperationCanceledError || reply.error() == QNetworkReply::TimeoutError) throw_failure(reply);
                throw NetError("RequestException", reply.errorString().toStdString());
            }
            r.content_type = reply.header(QNetworkRequest::ContentTypeHeader).toString().toStdString();
            return r;
        }
        if (reply.isOpen()) call.body += reply.readAll();
        const bool over = call.body.size() > call.limit;
        if (over && !call.capped) throw NetError("ContentTooLarge", "the reply is too large");
        // A server can name a wrong length and still send everything; any other reply cut short fails, but the server is there.
        if (reply.error() != QNetworkReply::NoError && !over && r.status >= 200 && r.status < 300 &&
            !Json::parse(call.body.toStdString())) {
            if (reply.error() == QNetworkReply::OperationCanceledError || reply.error() == QNetworkReply::TimeoutError) throw_failure(reply);
            throw NetError("RequestException", reply.errorString().toStdString());
        }
        r.body.assign(call.body.constData(), static_cast<size_t>(call.body.size()));
        r.content_type = reply.header(QNetworkRequest::ContentTypeHeader).toString().toStdString();
        r.encoding = encoding_from_content_type(r.content_type);
        r.headers["www-authenticate"] = QString::fromLatin1(reply.rawHeader("WWW-Authenticate")).toStdString();
        return r;
    }

    [[noreturn]] static void throw_failure(const QNetworkReply& reply) {
        const std::string msg = reply.errorString().toStdString();
        switch (reply.error()) {
        case QNetworkReply::TimeoutError:
        case QNetworkReply::OperationCanceledError: throw NetError("Timeout", msg);
        case QNetworkReply::ConnectionRefusedError:
        case QNetworkReply::RemoteHostClosedError:
        case QNetworkReply::HostNotFoundError:
        case QNetworkReply::NetworkSessionFailedError:
        case QNetworkReply::TemporaryNetworkFailureError:
        case QNetworkReply::SslHandshakeFailedError:
        case QNetworkReply::ProxyConnectionRefusedError:
        case QNetworkReply::ProxyConnectionClosedError:
        case QNetworkReply::ProxyNotFoundError:
        case QNetworkReply::UnknownNetworkError:
        case QNetworkReply::ProxyTimeoutError: throw NetError("ConnectionError", msg);
        default: throw NetError("RequestException", msg);
        }
    }

    const std::shared_ptr<Session> session_ = std::make_shared<Session>();
    std::mutex m_;
    std::string user_agent_ = "dopeIPTV/1.0";
    std::vector<std::pair<std::string, std::string>> headers_;
    std::string proxy_host_, proxy_user_, proxy_pass_;
    int proxy_port_ = 0;
    bool socks_ = false;
};

}  // namespace arm
