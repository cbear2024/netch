#include "Subscription.hpp"
#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QNetworkProxy>
#include <QTimer>
#include <cstdio>
#include <functional>

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    auto finish = [&](const netch::SubscriptionResult& r) {
        const auto data = QJsonDocument(QJsonObject{{"nodes", r.nodes}, {"metadata", r.metadata}, {"skipped", r.skipped}, {"error", r.error}}).toJson(QJsonDocument::Compact);
        std::fwrite(data.constData(), 1, size_t(data.size()), stdout); std::fflush(stdout);
        app.exit(r ? 0 : 1);
    };
    auto fail = [&](QString error) { finish({{}, {}, std::move(error)}); };
    // Credentials arrive on stdin, never in a process command line or diagnostics.
    QFile input; input.open(stdin, QIODevice::ReadOnly);
    const auto command = input.readLine(netch::subscriptionRequestLimit + 1);
    if (command.size() > netch::subscriptionRequestLimit || !command.endsWith('\n')) { fail(QStringLiteral("订阅请求无效")); return 1; }
    const auto request = QJsonDocument::fromJson(command).object();
    if (request.contains("pastedNodes")) {
        const auto data = QByteArray::fromBase64Encoding(request["pastedNodes"].toString().toLatin1(),
                                                        QByteArray::AbortOnBase64DecodingErrors);
        if (!data || data.decoded.isEmpty() || data.decoded.size() > netch::pastedNodeLimit) {
            fail(QStringLiteral("粘贴内容为空或超过 256 KiB")); return 1;
        }
        auto result = netch::parseSubscription(data.decoded);
        if (!result && result.error.isEmpty()) result.error = QStringLiteral("未识别到可导入的节点，请检查分享链接格式或协议");
        finish(result); return result ? 0 : 1;
    }
    if (request.contains("file")) {
        QFile file(request["file"].toString());
        if (!file.open(QIODevice::ReadOnly) || file.size() > netch::subscriptionBodyLimit) { fail(QStringLiteral("无法读取文件或文件超过 4 MiB")); return 1; }
        const auto r = netch::parseSubscription(file.read(netch::subscriptionBodyLimit + 1)); finish(r); return r ? 0 : 1;
    }
    const auto url = request["url"].toString(), userAgent = request["userAgent"].toString();
    if (!netch::validSubscriptionUrl(url) || userAgent.size() > 256 || userAgent.contains('\r') || userAgent.contains('\n')) {
        fail(QStringLiteral("订阅 URL 或 User-Agent 无效")); return 1;
    }
    QNetworkAccessManager network;
    network.setProxy(QNetworkProxy::NoProxy);
    QNetworkRequest req{QUrl(url)};
    req.setTransferTimeout(15000);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setMaximumRedirectsAllowed(5);
    QNetworkReply* activeReply = nullptr;
    QByteArray body;
    bool tooLarge = false;
    const auto read = [&](QNetworkReply* reply) {
        if (tooLarge) return;
        body += reply->read(netch::subscriptionBodyLimit + 1 - body.size());
        tooLarge = body.size() > netch::subscriptionBodyLimit;
    };
    QTimer deadline;
    deadline.setSingleShot(true);
    QObject::connect(&deadline, &QTimer::timeout, &app, [&] {
        if (activeReply) activeReply->abort();
    });
    std::function<void(bool)> fetch = [&](bool fallback) {
        const bool preferClash = userAgent.isEmpty() && !fallback;
        const auto agent = !userAgent.isEmpty() ? userAgent : preferClash
            ? QStringLiteral("Clash.Meta") : QStringLiteral("NetchNative/0.2 sing-box");
        req.setHeader(QNetworkRequest::UserAgentHeader, agent);
        req.setRawHeader("Accept", preferClash ? "text/yaml, application/yaml, application/json, text/plain, */*"
                                              : "application/json, text/yaml, text/plain, */*");
        auto* reply = network.get(req);
        activeReply = reply;
        reply->setReadBufferSize(64 * 1024);
        QObject::connect(reply, &QNetworkReply::readyRead, &app, [&, reply] {
            read(reply);
            if (tooLarge) reply->abort();
        });
        QObject::connect(reply, &QNetworkReply::finished, &app, [&, reply, preferClash] {
            read(reply);
            const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const bool received = reply->error() == QNetworkReply::NoError && status >= 200 && status < 300;
            QMap<QString, QString> headers;
            for (const auto& key : {"profile-title", "subscription-userinfo", "content-disposition"})
                headers[key] = QString::fromUtf8(reply->rawHeader(key));
            activeReply = nullptr;
            reply->deleteLater();
            if (tooLarge) { fail(QStringLiteral("订阅超过 4 MiB 上限")); return; }
            const auto result = received ? netch::parseSubscription(body, headers) : netch::SubscriptionResult{};
            if (preferClash && deadline.isActive() && ((received && !result) || status == 406 || status == 415)) {
                body.clear();
                fetch(true);
            } else if (received) {
                finish(result);
            } else {
                fail(QStringLiteral("订阅下载失败（网络、证书、HTTP 状态或超时），旧节点已保留"));
            }
        });
    };
    deadline.start(25000);
    fetch(false);
    return app.exec();
}
