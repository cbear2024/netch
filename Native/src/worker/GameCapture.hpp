#pragma once
#include <QLibrary>
#include <QJsonObject>
#include <QStringList>

class GameCapture {
public:
    ~GameCapture();
    QString start(const QString& executable, const QString& gameRoot, const QString& platform, const QString& corePath,
                  quint16 port, const QByteArray& user, const QByteArray& password, bool includePlatforms = true);
    void stop();
    QJsonObject counters();
    const QStringList& programs() const { return programs_; }
private:
    QLibrary library_;
    QStringList programs_;
    bool active_{};
};
