#include "HttpLatencyProbe.hpp"
#include <QDateTime>
#include <QHostAddress>
#include <QNetworkProxy>
#include <QSslError>

namespace netch {
bool validLatencyTarget(const QUrl& u) {
    return u.isValid() && (u.scheme() == "http" || u.scheme() == "https") && !u.host().isEmpty() &&
        u.userInfo().isEmpty() && u.fragment().isEmpty() && u.toEncoded().size() <= 2048 && u.port(443) > 0;
}
HttpLatencyProbe::HttpLatencyProbe(QObject* parent) : QObject(parent) {
    deadline_.setSingleShot(true); socket_.setReadBufferSize(32 * 1024);
    socket_.setProxy(QNetworkProxy::NoProxy); // The socket only connects to our owned loopback core.
    connect(&deadline_, &QTimer::timeout, this, [this] { finish(false, "timeout", QStringLiteral("真实连接测试超时")); });
    connect(&socket_, &QSslSocket::connected, this, [this] { socket_.write(QByteArray::fromHex("050102")); });
    connect(&socket_, &QSslSocket::readyRead, this, &HttpLatencyProbe::read);
    connect(&socket_, &QSslSocket::encrypted, this, &HttpLatencyProbe::request);
    connect(&socket_, &QSslSocket::sslErrors, this, [this](const QList<QSslError>&) { finish(false, "tls_error", QStringLiteral("测试地址 TLS 证书校验失败")); });
    connect(&socket_, &QSslSocket::errorOccurred, this, [this](auto error) {
        if (error == QAbstractSocket::RemoteHostClosedError) read();
        if (done_) return;
        finish(false, stage_ == Stage::Tls ? "tls_error" : "connection_failed",
            stage_ == Stage::Tls ? QStringLiteral("测试地址 TLS 握手失败") : QStringLiteral("节点链路、DNS 或目标连接失败"));
    });
}
void HttpLatencyProbe::start(const QUrl& target, quint16 port, const QByteArray& user, const QByteArray& password, int timeoutMs) {
    if (started_) return;
    started_ = true; target_ = target; user_ = user; password_ = password;
    if (!validLatencyTarget(target) || !port || user.isEmpty() || user.size() > 255 || password.size() > 255 || timeoutMs < 100 || timeoutMs > 15000) {
        finish(false, "invalid_request", QStringLiteral("测试地址或超时参数无效")); return;
    }
    elapsed_.start(); deadline_.start(timeoutMs);
    // Explicit SOCKS avoids Qt's built-in bypass of some loopback targets. A
    // failed node must never be replaced by a direct request to the target.
    socket_.connectToHost(QHostAddress::LocalHost, port);
}
void HttpLatencyProbe::read() {
    if (done_) return;
    incoming_ += socket_.readAll();
    const auto headerEnd = incoming_.indexOf("\r\n\r\n");
    if (incoming_.size() > 16 * 1024 && (stage_ != Stage::Http || headerEnd < 0 || headerEnd > 16 * 1024)) {
        finish(false, "invalid_response", QStringLiteral("测试响应头超过上限")); return;
    }
    if (stage_ == Stage::Hello && incoming_.size() >= 2) {
        if (incoming_.left(2) != QByteArray::fromHex("0502")) { finish(false, "proxy_error", QStringLiteral("测试核心 SOCKS5 协商失败")); return; }
        incoming_.remove(0, 2); stage_ = Stage::Authenticate;
        QByteArray auth(1, char(1)); auth.append(char(user_.size())); auth.append(user_); auth.append(char(password_.size())); auth.append(password_); socket_.write(auth);
    }
    if (stage_ == Stage::Authenticate && incoming_.size() >= 2) {
        if (incoming_.left(2) != QByteArray::fromHex("0100")) { finish(false, "proxy_error", QStringLiteral("测试核心 SOCKS5 认证失败")); return; }
        incoming_.remove(0, 2); stage_ = Stage::Connect;
        QByteArray command = QByteArray::fromHex("050100");
        const QHostAddress address(target_.host());
        if (address.protocol() == QAbstractSocket::IPv4Protocol) {
            command.append(char(1)); const auto ip = address.toIPv4Address();
            for (int shift = 24; shift >= 0; shift -= 8) command.append(char((ip >> shift) & 255));
        } else if (address.protocol() == QAbstractSocket::IPv6Protocol) {
            command.append(char(4)); const auto ip = address.toIPv6Address(); command.append(reinterpret_cast<const char*>(ip.c), 16);
        } else {
            const auto host = QUrl::toAce(target_.host());
            if (host.isEmpty() || host.size() > 255) { finish(false, "invalid_request", QStringLiteral("测试目标域名无效")); return; }
            command.append(char(3)); command.append(char(host.size())); command.append(host);
        }
        const auto port = target_.port(target_.scheme() == "https" ? 443 : 80);
        command.append(char(port >> 8)); command.append(char(port & 255)); socket_.write(command);
    }
    if (stage_ == Stage::Connect && incoming_.size() >= 4) {
        if (uchar(incoming_[0]) != 5 || incoming_[1] != 0 || incoming_[2] != 0) { finish(false, "connection_failed", QStringLiteral("节点未能建立目标连接")); return; }
        const auto type = uchar(incoming_[3]);
        if (type == 3 && incoming_.size() < 5) return;
        const auto length = type == 1 ? 10 : type == 4 ? 22 : type == 3 ? 7 + uchar(incoming_[4]) : 0;
        if (!length) { finish(false, "proxy_error", QStringLiteral("SOCKS5 连接响应无效")); return; }
        if (incoming_.size() < length) return;
        incoming_.remove(0, length);
        if (!incoming_.isEmpty()) { finish(false, "invalid_response", QStringLiteral("SOCKS5 连接包含意外数据")); return; }
        if (target_.scheme() == "https") {
            stage_ = Stage::Tls; socket_.setPeerVerifyName(target_.host()); socket_.setPeerVerifyMode(QSslSocket::VerifyPeer); socket_.startClientEncryption();
        } else request();
    }
    if (stage_ != Stage::Http) return;
    qsizetype end;
    while ((end = incoming_.indexOf("\r\n\r\n")) >= 0) {
        if (end > 16 * 1024) { finish(false, "invalid_response", QStringLiteral("测试响应头超过上限")); return; }
        const auto statusLine = incoming_.left(incoming_.indexOf("\r\n"));
        const auto parts = statusLine.split(' ');
        bool valid = false; const auto status = parts.size() >= 2 ? parts[1].toInt(&valid) : 0;
        if (!valid || parts[1].size() != 3 || (parts[0] != "HTTP/1.1" && parts[0] != "HTTP/1.0") || status < 100 || status > 599) {
            finish(false, "invalid_response", QStringLiteral("目标未返回有效 HTTP 响应头")); return;
        }
        incoming_.remove(0, end + 4);
        if (status >= 100 && status < 200 && status != 101) continue;
        if (status >= 200 && status <= 299) finish(true, "success", QStringLiteral("经节点收到 HTTP 响应"), status);
        else finish(false, "http_status", QStringLiteral("测试地址返回非 2xx 状态（%1）").arg(status), status);
        return;
    }
}
void HttpLatencyProbe::request() {
    if (done_) return;
    stage_ = Stage::Http;
    auto path = target_.path(QUrl::FullyEncoded).toUtf8(); if (path.isEmpty()) path = "/";
    if (target_.hasQuery()) path += "?" + target_.query(QUrl::FullyEncoded).toUtf8();
    auto host = target_.host().contains(':') ? "[" + target_.host().toUtf8() + "]" : QUrl::toAce(target_.host());
    const auto defaultPort = target_.scheme() == "https" ? 443 : 80;
    if (target_.port(defaultPort) != defaultPort) host += ":" + QByteArray::number(target_.port());
    socket_.write("GET " + path + " HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\nCache-Control: no-cache, no-store\r\nUser-Agent: NetchNative-LinkProbe/0.2\r\nAccept: */*\r\n\r\n");
}
void HttpLatencyProbe::cancel() { if (started_ && !done_) finish(false, "cancelled", QStringLiteral("测试已取消")); }
void HttpLatencyProbe::finish(bool success, QString category, QString detail, int status) {
    if (done_) return;
    done_ = true; deadline_.stop();
    QJsonObject result{{"state", "latency_result"}, {"ok", success}, {"category", category}, {"detail", detail},
        {"httpStatus", status}, {"target", target_.toString()}, {"method", "HTTP response headers via node"},
        {"sampledAt", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)}};
    if (success) result["latencyMs"] = double(elapsed_.nsecsElapsed()) / 1000000.0;
    socket_.abort(); emit completed(result);
}
}
