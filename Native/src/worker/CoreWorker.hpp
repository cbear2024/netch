#pragma once
#include "Profile.hpp"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QProcess>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>

class CoreWorker final : public QObject {
    Q_OBJECT
public:
    explicit CoreWorker(QObject* parent = nullptr);
    void start(const QString& corePath, const QString& profilePath, quint16 port,
               bool allowAutomaticPort = false, const QString& gameRulePath = {}, bool useProbeIdentity = false);
    quint16 relayPort() const { return relayPort_; }
    void stop();
    void fail(const QString& detail);
signals:
    void stopping();
    void diagnosticsClosed();
    void localReady(quint16 port, QByteArray user, QByteArray password);
private:
    enum class Stage { Idle, Checking, Starting, Hello, Authenticate, Associate, Ready, Stopping, Failed };
    void emitEvent(const QString& state, const QString& detail = {}, QJsonObject fields = {});
    void connectProbe();
    void readProbe();
    void launch();
    void childExited(int code, QProcess::ExitStatus status);
    Stage stage_{Stage::Idle};
    QProcess core_;
    QTcpSocket probe_;
    QTimer deadline_, retry_, stopDeadline_;
    QElapsedTimer timer_;
    QTemporaryDir privateDir_;
    QByteArray reply_;
    QByteArray localUser_, localPassword_;
    QByteArray probeUser_;
    QString corePath_, configPath_;
    quint16 port_{};
    quint16 relayPort_{};
    bool failed_{};
};
