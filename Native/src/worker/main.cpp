#include "CoreWorker.hpp"
#include "GameCapture.hpp"
#include "StunProbe.hpp"
#include <QCommandLineParser>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#ifndef Q_OS_WIN
#include <QSocketNotifier>
#include <unistd.h>
#endif
#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addOptions({QCommandLineOption("core", "Absolute path to sing-box", "path"),
        QCommandLineOption("profile", "Single-node profile JSON", "path"),
        QCommandLineOption("port", "Loopback SOCKS port", "port", "17890"),
        QCommandLineOption("game", "Exact game executable path", "path"),
        QCommandLineOption("game-root", "Installed game directory", "path"),
        QCommandLineOption("game-platform", "Game launch platform", "name"),
        QCommandLineOption("game-rule", "Local game destination CIDR rules", "path"),
        QCommandLineOption("include-platforms", "Also accelerate installed game platform clients"),
        QCommandLineOption("stun", "STUN host for UDP diagnostics", "host"),
        QCommandLineOption("stun-port", "STUN port", "port", "19302")});
    parser.process(app);
#ifdef Q_OS_WIN
    // Nested job includes the core child. UI/worker crashes close their handles
    // and reap descendants; no orphaned proxy processes survive a failed stop.
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits)) ||
        !AssignProcessToJobObject(job, GetCurrentProcess())) {
        if (job) CloseHandle(job);
        std::fputs("{\"state\":\"failed\",\"detail\":\"无法建立核心进程作业对象\"}\n", stdout); return 2;
    }
    // job intentionally remains open until process teardown.
#endif
    GameCapture capture;
    CoreWorker worker;
    QTimer stats;
    StunProbe stun;
    bool validStunPort = false;
    const auto stunPort = parser.value("stun-port").toUShort(&validStunPort);
    const auto stunHost = parser.value("stun");
    const bool hasCaptureTarget = parser.isSet("game") || parser.isSet("include-platforms");
    const bool measureUdp = hasCaptureTarget && !stunHost.isEmpty() && validStunPort && stunPort != 0;
    const auto publish = [](QJsonObject event) {
        const auto json = QJsonDocument(event).toJson(QJsonDocument::Compact) + '\n';
        std::fwrite(json.constData(), 1, size_t(json.size()), stdout); std::fflush(stdout);
    };
    QObject::connect(&worker, &CoreWorker::stopping, &stats, [&] { stun.stop(); stats.stop(); capture.stop(); });
    QObject::connect(&stun, &StunProbe::sample, &stats, [&](QJsonObject event) {
        event["state"] = "udp_probe"; publish(event);
    });
    QObject::connect(&worker, &CoreWorker::diagnosticsClosed, &stats, [&] {
        stun.stop();
        publish({{"state", "udp_probe"}, {"status", "unavailable"}});
    });
    QObject::connect(&stats, &QTimer::timeout, &worker, [&] {
        auto event = capture.counters(); event["state"] = "capture_stats"; publish(event);
    });
    if (hasCaptureTarget) QObject::connect(&worker, &CoreWorker::localReady, &worker, [&](quint16 port, const QByteArray& user, const QByteArray& password) {
        const bool includePlatforms = parser.isSet("include-platforms");
        const auto error = capture.start(parser.value("game"), parser.value("game-root"), parser.value("game-platform"),
                                         parser.value("core"), port, user, password, includePlatforms);
        if (!error.isEmpty()) { worker.fail(error); return; }
        const auto detail = parser.isSet("game-rule")
            ? QStringLiteral("游戏转发已启用，命中规则的目标经节点转发")
            : !parser.isSet("game")
                ? QStringLiteral("已启用游戏平台加速（TCP / UDP）")
                : includePlatforms
                    ? QStringLiteral("已启用游戏与游戏平台联合加速（TCP / UDP）")
                    : QStringLiteral("已启用所选游戏进程的 TCP / UDP 转发");
        publish({{"state", "capture_ready"}, {"detail", detail}, {"captureActive", true},
                 {"programs", QJsonArray::fromStringList(capture.programs())}});
        stats.start(1000);
        if (measureUdp) stun.start(worker.relayPort(), stunHost, stunPort);
    });
    // Parent control is a pipe. Poll available bytes without a detached reader,
    // so EOF, stop and QObject destruction cannot race a dangling worker pointer.
    QByteArray control;
    QTimer controlTimer;
#ifdef Q_OS_WIN
    QObject::connect(&controlTimer, &QTimer::timeout, &worker, [&] {
        const auto input = GetStdHandle(STD_INPUT_HANDLE);
        DWORD available = 0;
        if (!PeekNamedPipe(input, nullptr, 0, nullptr, &available, nullptr)) { worker.stop(); return; }
        if (!available) return;
        char bytes[1024]; DWORD count = 0;
        if (!ReadFile(input, bytes, qMin<DWORD>(available, sizeof(bytes)), &count, nullptr) || count == 0) { worker.stop(); return; }
        control.append(bytes, qsizetype(count));
        if (control.contains('\n') || control.size() >= 1024) worker.stop();
    });
    controlTimer.start(50);
#else
    QSocketNotifier notifier(STDIN_FILENO, QSocketNotifier::Read);
    QObject::connect(&notifier, &QSocketNotifier::activated, &worker, [&] {
        char bytes[1024]; const auto count = ::read(STDIN_FILENO, bytes, sizeof(bytes));
        if (count <= 0) { notifier.setEnabled(false); worker.stop(); return; }
        control.append(bytes, qsizetype(count));
        if (control.contains('\n') || control.size() >= 1024) { notifier.setEnabled(false); worker.stop(); }
    });
#endif
    bool valid = false;
    const auto port = parser.value("port").toUInt(&valid);
    QTimer::singleShot(0, &worker, [&] {
        if (parser.isSet("game") && QFileInfo(parser.value("game")).canonicalFilePath().compare(
            QFileInfo(parser.value("core")).canonicalFilePath(), Qt::CaseInsensitive) == 0)
            worker.fail(QStringLiteral("游戏主程序不能是代理核心"));
        else if (!valid || port == 0 || port > 65535) worker.stop();
        else if (parser.isSet("game-rule") && !hasCaptureTarget)
            worker.fail(QStringLiteral("游戏规则必须与游戏或平台加速一起启用"));
        else worker.start(QFileInfo(parser.value("core")).absoluteFilePath(), parser.value("profile"), quint16(port), false,
                          parser.value("game-rule"), measureUdp);
    });
    return app.exec();
}
