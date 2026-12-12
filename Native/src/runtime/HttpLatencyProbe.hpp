#pragma once
#include <QElapsedTimer>
#include <QJsonObject>
#include <QSslSocket>
#include <QTimer>
#include <QUrl>

namespace netch {
bool validLatencyTarget(const QUrl&);
// One fresh request per instance: no connection reuse, cache or direct fallback.
class HttpLatencyProbe final : public QObject {
    Q_OBJECT
public:
    explicit HttpLatencyProbe(QObject* parent = nullptr);
    void start(const QUrl& target, quint16 proxyPort, const QByteArray& user, const QByteArray& password, int timeoutMs);
    void cancel();
signals:
    void completed(QJsonObject result);
private:
    void finish(bool success, QString category, QString detail, int status = 0);
    void read();
    void request();
    enum class Stage { Hello, Authenticate, Connect, Tls, Http };
    Stage stage_{Stage::Hello};
    QSslSocket socket_;
    QByteArray incoming_, user_, password_;
    QTimer deadline_;
    QElapsedTimer elapsed_;
    QUrl target_;
    bool started_{}, done_{};
};
}
