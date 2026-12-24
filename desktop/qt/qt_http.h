// The HttpTransport the application uses: Qt Network, one blocking GET at a time on the calling (worker) thread.
#pragma once
#include <QEventLoop>
#include <QAuthenticator>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrl>
#include <memory>
#include <mutex>
#include "../core/http.h"

namespace arm {

class QtHttp : public HttpTransport {
public:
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

        // A manager belongs to the thread that made it: one per call keeps this safe from any worker.
        // (A manager kept per thread, so connections were reused, crashed the application: do not bring it back without a long
        // test.)
        QNetworkAccessManager nam;
        if (!ph.empty()) {
            QNetworkProxy px(socks ? QNetworkProxy::Socks5Proxy : QNetworkProxy::HttpProxy, QString::fromStdString(ph),
                             static_cast<quint16>(pport), QString::fromStdString(pu), QString::fromStdString(pp));
            nam.setProxy(px);
        }
        QNetworkRequest req(QUrl::fromEncoded(QByteArray::fromStdString(full)));
        req.setHeader(QNetworkRequest::UserAgentHeader, QString::fromStdString(ua));
        for (const auto& h : headers) req.setRawHeader(QByteArray::fromStdString(h.first), QByteArray::fromStdString(h.second));
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setMaximumRedirectsAllowed(30);
        // Qt has one inactivity timeout; Python's (connect, read) pair becomes the longer of the two.
        req.setTransferTimeout(static_cast<int>(std::max(connect_timeout, read_timeout) * 1000));

        for (const auto& h : rq.headers)
            req.setRawHeader(QByteArray::fromStdString(h.first), QByteArray::fromStdString(h.second));
        if (rq.auth.kind == "basic")
            req.setRawHeader("Authorization", "Basic " + QByteArray::fromStdString(rq.auth.user + ":" + rq.auth.pass).toBase64());
        if (rq.auth.on())
            QObject::connect(&nam, &QNetworkAccessManager::authenticationRequired, &nam, [&](QNetworkReply*, QAuthenticator* a) {
                a->setUser(QString::fromStdString(rq.auth.user));
                a->setPassword(QString::fromStdString(rq.auth.pass));
            });
        std::unique_ptr<QNetworkReply> reply;
        if (rq.method == "POST") {
            req.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
            reply.reset(nam.post(req, QByteArray::fromStdString(form_encode(rq.form))));
        } else
            reply.reset(nam.get(req));
        QEventLoop loop;
        if (rq.on_data)
            QObject::connect(reply.get(), &QNetworkReply::downloadProgress, &loop,
                             [&](qint64 got, qint64 total) { rq.on_data(got, total > 0 ? total : 0); });
        QByteArray acc;  // read as it comes; the transfer stops past the limit
        const long long limit = rq.max_bytes > 0 ? rq.max_bytes : HttpRequest::MAX_BODY;
        QObject::connect(reply.get(), &QNetworkReply::readyRead, &loop, [&] {
            acc += reply->readAll();
            if (acc.size() > limit) reply->abort();
        });
        QObject::connect(reply.get(), &QNetworkReply::finished, &loop, &QEventLoop::quit);
        loop.exec();

        QVariant st = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
        if (!st.isValid()) throw_failure(*reply);  // no HTTP reply at all
        HttpResponse r;
        r.status = st.toInt();
        const QByteArray body = reply->isOpen() ? acc + reply->readAll() : acc;
        if (rq.max_bytes == 0 && body.size() > limit) throw NetError("ContentTooLarge", "the reply is too large");
        const bool cut_off = reply->error() != QNetworkReply::NoError && body.size() <= limit;
        if (cut_off && r.status >= 200 && r.status < 300) throw_failure(*reply);
        r.body.assign(body.constData(), static_cast<size_t>(body.size()));
        r.content_type = reply->header(QNetworkRequest::ContentTypeHeader).toString().toStdString();
        r.encoding = encoding_from_content_type(r.content_type);
        r.headers["www-authenticate"] = QString::fromLatin1(reply->rawHeader("WWW-Authenticate")).toStdString();
        return r;
    }

private:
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

    std::mutex m_;
    std::string user_agent_ = "dopeIPTV/1.0";
    std::vector<std::pair<std::string, std::string>> headers_;
    std::string proxy_host_, proxy_user_, proxy_pass_;
    int proxy_port_ = 0;
    bool socks_ = false;
};

}  // namespace arm
