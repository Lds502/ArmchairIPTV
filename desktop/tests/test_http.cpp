// The application's connection to servers, against a local server that also misbehaves.
#include <QCoreApplication>
#include <QHash>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QTimer>
#include <atomic>
#include <cstdio>
#include <thread>
#include "../qt/qt_http.h"
using namespace arm;
static int checks = 0, failures = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

struct Server : QTcpServer {
    std::atomic<int> connections{0};
    Server() {
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket* s = nextPendingConnection()) {
                connections++;
                connect(s, &QTcpSocket::readyRead, this, [this, s] { answer(s); });
                connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
            }
        });
    }
    QHash<QTcpSocket*, QByteArray> got_;
    static QByteArray reply(const QByteArray& body, const QByteArray& extra = "", const QByteArray& status = "200 OK") {
        return "HTTP/1.1 " + status + "\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n" + extra + "\r\n" + body;
    }
    void answer(QTcpSocket* s) {
        QByteArray& in = got_[s];
        in += s->readAll();
        if (!in.contains("\r\n\r\n")) return;
        const QByteArray head = in;
        in.clear();
        const QByteArray path = head.split(' ').value(1);
        if (path == "/cut") {
            s->write("HTTP/1.1 200 OK\r\nContent-Length: 1000\r\n\r\n[{\"half\":");
            s->disconnectFromHost();
        } else if (path == "/long") {
            s->write("HTTP/1.1 200 OK\r\nContent-Length: 1000\r\n\r\n[{\"whole\":1}]");
            s->disconnectFromHost();
        } else if (path == "/stall") {
            s->write("HTTP/1.1 200 OK\r\nContent-Length: 1000\r\n\r\n[{\"half\":");
        } else if (path == "/slow") {
            QTimer::singleShot(1500, s, [s] { s->write(reply("ok")); });
        } else if (path == "/never") {
        } else if (path == "/big") {
            s->write(reply(QByteArray(200000, 'x')));
        } else if (path == "/missing") {
            s->write(reply("no such thing", "", "404 Not Found"));
        } else if (path == "/login") {
            const bool ok = head.toLower().contains("authorization: basic " + QByteArray("user:pass").toBase64().toLower());
            s->write(ok ? reply("in") : reply("", "WWW-Authenticate: Basic realm=\"box\"\r\n", "401 Unauthorized"));
        } else if (path == "/cookie-set") {
            s->write(reply("set", "Set-Cookie: a=server; Path=/\r\n"));
        } else if (path == "/echo") {
            s->write(reply(head));
        } else
            s->write(reply("ok"));
    }
};

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QThread server_thread;
    Server server;
    CHECK(server.listen(QHostAddress::LocalHost));
    const std::string at = "http://127.0.0.1:" + std::to_string(server.serverPort());
    server.moveToThread(&server_thread);
    server_thread.start();

    QtHttp http;
    auto get = [&](const std::string& path, long long max = 0) {
        HttpRequest r;
        r.url = at + path;
        r.read_timeout = 5;
        r.connect_timeout = 5;
        r.max_bytes = max;
        return http.send(r);
    };
    auto fails_as = [&](const std::string& path) {
        try {
            get(path);
        } catch (const NetError& e) { return e.kind; }
        return std::string("no error");
    };

    CHECK(get("/").body == "ok");
    CHECK(get("/missing").status == 404 && get("/missing").body == "no such thing");
    CHECK(get("/big").body.size() == 200000);
    CHECK(get("/big", 1000).body.size() > 1000);
    CHECK(fails_as("/cut") == "RequestException");
    CHECK(get("/long").body == "[{\"whole\":1}]");
    std::string stalled;
    try {
        HttpRequest r;
        r.url = at + "/stall";
        r.read_timeout = r.connect_timeout = 1;
        http.send(r);
    } catch (const NetError& e) { stalled = e.kind; }
    CHECK(stalled == "Timeout");

    HttpRequest login;
    login.url = at + "/login";
    CHECK(http.send(login).status == 401);
    login.auth = {"basic", "user", "pass"};
    CHECK(http.send(login).body == "in");

    get("/cookie-set");
    HttpRequest own;
    own.url = at + "/echo";
    own.headers = {{"Cookie", "mac=mine"}};
    std::string sent = http.send(own).body;
    CHECK(sent.find("mac=mine") != std::string::npos && sent.find("a=server") == std::string::npos);

    int before = server.connections;
    std::vector<std::thread> workers;
    std::atomic<int> good{0};
    for (int w = 0; w < 8; w++)
        workers.emplace_back([&] {
            for (int i = 0; i < 50; i++) good += get("/").body == "ok";
        });
    for (auto& t : workers) t.join();
    CHECK(good == 400);
    std::printf("400 requests from 8 threads opened %d connections\n", server.connections - before);
    CHECK(server.connections - before <= 8);

    std::atomic<int> answered{0};
    std::vector<std::thread> crowd;
    for (int w = 0; w < 20; w++)
        crowd.emplace_back([&] {
            HttpRequest r;
            r.url = at + "/slow";
            r.read_timeout = r.connect_timeout = 2;
            try {
                answered += http.send(r).body == "ok";
            } catch (const NetError&) {}
        });
    for (auto& t : crowd) t.join();
    CHECK(answered == 20);

    std::string ended;
    std::thread waiting([&] { ended = fails_as("/never"); });
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    auto t0 = std::chrono::steady_clock::now();
    http.cancel();
    waiting.join();
    CHECK(ended == "Cancelled");
    CHECK(fails_as("/") == "Cancelled");
    CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::seconds(1));
    CHECK(QtHttp().send(login).body == "in");
    NetThread::stop();
    CHECK(fails_as("/") == "Cancelled");

    server_thread.quit();
    server_thread.wait();
    std::printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
