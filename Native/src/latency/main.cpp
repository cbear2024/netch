#include "CoreWorker.hpp"
#include "HttpLatencyProbe.hpp"
#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <cstdio>
#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <QSocketNotifier>
#include <unistd.h>
#endif

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const auto output = [](const QJsonObject& event) {
        const auto data = QJsonDocument(event).toJson(QJsonDocument::Compact) + '\n';
        std::fwrite(data.constData(), 1, size_t(data.size()), stdout); std::fflush(stdout);
    };
#ifdef Q_OS_WIN
    // Same lifetime boundary as netch_worker: process teardown also reaps core.
    const HANDLE job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{}; limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits)) || !AssignProcessToJobObject(job, GetCurrentProcess())) {
        if (job) CloseHandle(job);
        output({{"state", "failed"}, {"detail", QStringLiteral("无法建立测试进程作业对象")}}); return 2;
    }
    // The handle intentionally stays open until process teardown.
#endif
    QFile input; input.open(stdin, QIODevice::ReadOnly | QIODevice::Unbuffered);
    const auto command = input.readLine(128 * 1024 + 1);
    QJsonParseError error; const auto request = QJsonDocument::fromJson(command, &error).object();
    const QUrl target(request["target"].toString(), QUrl::StrictMode);
    const auto timeout = request["timeoutMs"].toInt(8000);
    if (command.size() > 128 * 1024 || !command.endsWith('\n') || error.error != QJsonParseError::NoError ||
        !netch::validLatencyTarget(target) || timeout < 100 || timeout > 15000) {
        output({{"state", "failed"}, {"detail", QStringLiteral("真实连接测试请求无效")}}); return 1;
    }
    CoreWorker core;
    netch::HttpLatencyProbe probe;
    QObject::connect(&core, &CoreWorker::localReady, &probe, [&](quint16 port, const QByteArray& user, const QByteArray& password) {
        probe.start(target, port, user, password, timeout);
    });
    QObject::connect(&probe, &netch::HttpLatencyProbe::completed, &core, [&](const QJsonObject& event) { output(event); core.stop(); });
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &probe, &netch::HttpLatencyProbe::cancel);
    // Keep stdin open: cancellation or parent EOF stops the owned core, too.
    QByteArray control;
#ifdef Q_OS_WIN
    QTimer controlTimer;
    QObject::connect(&controlTimer, &QTimer::timeout, &core, [&] {
        DWORD available = 0; const auto handle = GetStdHandle(STD_INPUT_HANDLE);
        if (!PeekNamedPipe(handle, nullptr, 0, nullptr, &available, nullptr)) { core.stop(); return; }
        if (!available) return;
        char bytes[1024]; DWORD count = 0;
        if (!ReadFile(handle, bytes, qMin<DWORD>(available, sizeof(bytes)), &count, nullptr) || count == 0) { core.stop(); return; }
        control.append(bytes, qsizetype(count)); if (control.contains('\n') || control.size() >= 1024) { probe.cancel(); core.stop(); }
    });
    controlTimer.start(50);
#else
    QSocketNotifier notifier(STDIN_FILENO, QSocketNotifier::Read);
    QObject::connect(&notifier, &QSocketNotifier::activated, &core, [&] {
        char bytes[1024]; const auto count = ::read(STDIN_FILENO, bytes, sizeof(bytes));
        if (count <= 0) { notifier.setEnabled(false); core.stop(); return; }
        control.append(bytes, qsizetype(count));
        if (control.contains('\n') || control.size() >= 1024) { notifier.setEnabled(false); probe.cancel(); core.stop(); }
    });
#endif
    QTimer::singleShot(0, &core, [&] { core.start(request["core"].toString(), request["profile"].toString(), 0, true); });
    return app.exec();
}
