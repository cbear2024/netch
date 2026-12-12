#include "CoreWorker.hpp"
#include "GameRoutes.hpp"
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonArray>
#include <QTcpServer>
#include <QUuid>
#include <cstdio>
#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

CoreWorker::CoreWorker(QObject* parent) : QObject(parent) {
    deadline_.setSingleShot(true); stopDeadline_.setSingleShot(true);
    retry_.setSingleShot(true); retry_.setInterval(100);
    connect(&deadline_, &QTimer::timeout, this, [this] { fail(QStringLiteral("核心启动或 SOCKS5 握手超时")); });
    connect(&stopDeadline_, &QTimer::timeout, this, [this] { core_.kill(); });
    connect(&retry_, &QTimer::timeout, this, &CoreWorker::connectProbe);
    connect(&core_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) fail(QStringLiteral("无法启动核心可执行文件"));
    });
    connect(&core_, &QProcess::readyReadStandardOutput, this, [this] { core_.readAllStandardOutput(); });
    connect(&core_, &QProcess::readyReadStandardError, this, [this] {
        // Drain output without forwarding profile secrets or an unbounded log.
        core_.readAllStandardError();
    });
    connect(&core_, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this, &CoreWorker::childExited);
    connect(&probe_, &QTcpSocket::connected, this, [this] {
        probe_.setSocketOption(QAbstractSocket::KeepAliveOption, 1);
        stage_ = Stage::Hello; reply_.clear();
        probe_.write(QByteArray::fromHex("050102"));
    });
    connect(&probe_, &QTcpSocket::readyRead, this, &CoreWorker::readProbe);
    connect(&probe_, &QTcpSocket::errorOccurred, this, [this](auto) {
        if (stage_ == Stage::Starting) retry_.start();
        else if (stage_ == Stage::Hello || stage_ == Stage::Authenticate || stage_ == Stage::Associate ||
                 (stage_ == Stage::Ready && probeUser_.isEmpty()))
            fail(QStringLiteral("SOCKS5 控制连接中断"));
    });
    connect(&probe_, &QTcpSocket::disconnected, this, [this] {
        if (stage_ != Stage::Ready) return;
        if (probeUser_.isEmpty()) fail(QStringLiteral("UDP Associate 控制连接已关闭"));
        else emit diagnosticsClosed();
    });
#ifdef Q_OS_WIN
    core_.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) { args->flags |= CREATE_NO_WINDOW; });
#endif
}
void CoreWorker::emitEvent(const QString& state, const QString& detail, QJsonObject fields) {
    fields.insert("state", state); fields.insert("detail", detail);
    const auto line = QJsonDocument(fields).toJson(QJsonDocument::Compact) + '\n';
    std::fwrite(line.constData(), 1, size_t(line.size()), stdout); std::fflush(stdout);
}
void CoreWorker::start(const QString& corePath, const QString& profilePath, quint16 port,
                       bool allowAutomaticPort, const QString& gameRulePath, bool useProbeIdentity) {
    if (stage_ != Stage::Idle) return;
    const auto profile = netch::readProfile(profilePath);
    if (!profile) { fail(profile.error); return; }
    if (!QFileInfo(corePath).isFile() || !QFileInfo(corePath).isAbsolute()) {
        fail(QStringLiteral("请选择 sing-box 可执行文件的绝对路径")); return;
    }
    if (!privateDir_.isValid()) { fail(QStringLiteral("无法创建私有配置目录")); return; }
    // Refuse a foreign listener. Never kill another process to acquire a port.
    QTcpServer reservation;
    if ((!port && !allowAutomaticPort) || !reservation.listen(QHostAddress::LocalHost, port)) { fail(QStringLiteral("本地端口被占用")); return; }
    port = reservation.serverPort();
    reservation.close(); // Readiness handshake also checks the process is still alive.
    port_ = port; corePath_ = corePath; configPath_ = privateDir_.filePath("core.json");
    QFile config(configPath_);
    // Per-run authentication makes readiness unambiguous even if an unrelated
    // process races us for the released loopback port.
    localUser_ = QUuid::createUuid().toByteArray(QUuid::Id128);
    localPassword_ = QUuid::createUuid().toByteArray(QUuid::Id128);
    const auto routes = gameRulePath.isEmpty() ? netch::GameRoutes{} : netch::readGameRoutes(gameRulePath);
    if (!routes.error.isEmpty()) { fail(routes.error); return; }
    auto document = netch::singBoxConfig(profile.profile, port, routes);
    auto inbounds = document.value("inbounds").toArray();
    auto inbound = inbounds[0].toObject();
    QJsonArray users{QJsonObject{{"username", QString::fromLatin1(localUser_)}, {"password", QString::fromLatin1(localPassword_)}}};
    if (useProbeIdentity) {
        probeUser_ = QUuid::createUuid().toByteArray(QUuid::Id128);
        users.append(QJsonObject{{"username", QString::fromLatin1(probeUser_)}, {"password", QString::fromLatin1(localPassword_)}});
        auto route = document.value("route").toObject();
        auto rules = route.value("rules").toArray();
        rules.prepend(QJsonObject{{"auth_user", QString::fromLatin1(probeUser_)}, {"network", "udp"},
                                  {"action", "route"}, {"outbound", "proxy"}});
        route["rules"] = rules;
        document["route"] = route;
    }
    inbound.insert("users", users);
    inbounds[0] = inbound; document["inbounds"] = inbounds;
    const auto serialized = QJsonDocument(document).toJson();
    if (!config.open(QIODevice::WriteOnly) || config.write(serialized) != serialized.size()) {
        fail(QStringLiteral("无法写入核心配置")); return;
    }
    config.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner); config.close();
    stage_ = Stage::Checking;
    emitEvent("checking", QStringLiteral("正在运行 sing-box check"));
    deadline_.start(10000);
    core_.setProgram(corePath_); core_.setArguments({"check", "-c", configPath_}); core_.start();
}
void CoreWorker::launch() {
    stage_ = Stage::Starting;
    emitEvent("starting", QStringLiteral("配置校验通过，正在验证本地 UDP Associate"));
    core_.setArguments({"run", "-c", configPath_}); core_.start();
    timer_.start(); deadline_.start(10000); retry_.start();
}
void CoreWorker::connectProbe() {
    if (stage_ != Stage::Starting) return;
    probe_.abort(); probe_.connectToHost(QHostAddress::LocalHost, port_);
}
void CoreWorker::readProbe() {
    reply_ += probe_.readAll();
    if (reply_.size() > 512) { fail(QStringLiteral("SOCKS5 响应过大")); return; }
    if (stage_ == Stage::Hello && reply_.size() >= 2) {
        if (reply_.left(2) != QByteArray::fromHex("0502")) { fail(QStringLiteral("SOCKS5 方法协商失败")); return; }
        reply_.remove(0, 2); stage_ = Stage::Authenticate;
        const auto& username = probeUser_.isEmpty() ? localUser_ : probeUser_;
        QByteArray auth(1, char(1)); auth.append(char(username.size())); auth.append(username);
        auth.append(char(localPassword_.size())); auth.append(localPassword_); probe_.write(auth);
    }
    if (stage_ == Stage::Authenticate && reply_.size() >= 2) {
        if (reply_.left(2) != QByteArray::fromHex("0100")) { fail(QStringLiteral("SOCKS5 本地身份验证失败")); return; }
        reply_.remove(0, 2); stage_ = Stage::Associate;
        probe_.write(QByteArray::fromHex("05030001000000000000"));
    }
    if (stage_ != Stage::Associate || reply_.size() < 4) return;
    if (quint8(reply_[0]) != 5 || reply_[1] != 0 || reply_[2] != 0) { fail(QStringLiteral("核心拒绝 UDP Associate")); return; }
    const auto type = quint8(reply_[3]);
    if (type == 3 && reply_.size() < 5) return;
    const auto size = type == 1 ? 10 : type == 4 ? 22 : type == 3 ? 7 + quint8(reply_[4]) : 0;
    if (!size) { fail(QStringLiteral("SOCKS5 地址类型无效")); return; }
    if (reply_.size() < size) return;
    relayPort_ = quint16((quint8(reply_[size - 2]) << 8) | quint8(reply_[size - 1]));
    if (!relayPort_) { fail(QStringLiteral("UDP 中继端口无效")); return; }
    if (core_.state() != QProcess::Running) { fail(QStringLiteral("核心提前退出")); return; }
    stage_ = Stage::Ready; deadline_.stop();
    emitEvent("ready", QStringLiteral("本地 SOCKS5 UDP 关联已建立；尚未接管游戏流量"),
        {{"localPort", port_}, {"corePid", double(core_.processId())},
         {"startupMs", double(timer_.elapsed())}, {"captureActive", false}});
    emit localReady(port_, localUser_, localPassword_);
    // Keep the control connection alive. This is local readiness, NOT game RTT,
    // remote UDP reachability, a NAT classification or an acceleration result.
}
void CoreWorker::fail(const QString& detail) {
    if (failed_ || stage_ == Stage::Stopping) return;
    failed_ = true; stage_ = Stage::Failed;
    emitEvent("failed", detail);
    stop();
}
void CoreWorker::stop() {
    if (stage_ == Stage::Stopping) return;
    stage_ = Stage::Stopping;
    emit stopping();
    deadline_.stop(); retry_.stop(); probe_.abort();
    if (core_.state() == QProcess::NotRunning) {
        if (!failed_) emitEvent("stopped", QStringLiteral("节点已停止"));
        QCoreApplication::exit(failed_ ? 1 : 0); return;
    }
    // Isolated core has no driver or OS routes. Termination is safe to bound.
    core_.terminate(); stopDeadline_.start(1500);
}
void CoreWorker::childExited(int code, QProcess::ExitStatus status) {
    if (stage_ == Stage::Stopping) {
        stopDeadline_.stop(); if (!failed_) emitEvent("stopped", QStringLiteral("节点已停止"));
        QCoreApplication::exit(failed_ ? 1 : 0);
    } else if (stage_ == Stage::Checking) {
        if (code == 0 && status == QProcess::NormalExit) launch();
        else fail(QStringLiteral("sing-box check 未通过（协议、版本或配置不兼容）"));
    } else fail(QStringLiteral("核心异常退出，连接已停止"));
}
