#pragma once
#include "netch/SocksDatagram.hpp"
#include <QElapsedTimer>
#include <QJsonObject>
#include <QTimer>
#include <QUdpSocket>

class StunProbe : public QObject {
    Q_OBJECT
public:
    explicit StunProbe(QObject* parent = nullptr);
    void start(quint16 relayPort, const QString& host, quint16 port);
    void stop();
signals:
    void sample(QJsonObject values);
private:
    void send();
    void receive();
    void record(bool success, const QString& mapping = {});
    QUdpSocket socket_;
    QTimer latencyTimer_, lossTimer_, timeout_;
    QElapsedTimer elapsed_;
    netch::SocksAddress target_;
    QByteArray request_;
    int lossCompleted_{};
    int lossMissed_{};
    int jitterSamples_{};
    int consecutiveTimeouts_{};
    double lastRttMs_{};
    double jitterMs_{};
    bool hasLastRtt_{};
    bool lossMeasuring_{};
    bool latencyDue_{};
    quint16 relayPort_{};
    int lookupId_{-1};
};
