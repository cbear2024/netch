#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QString>

namespace netch {
constexpr qsizetype subscriptionBodyLimit = 4 * 1024 * 1024;
constexpr int subscriptionNodeLimit = 512;
constexpr qsizetype pastedNodeLimit = 256 * 1024;
constexpr qsizetype subscriptionRequestLimit = 4 * ((pastedNodeLimit + 2) / 3) + 8192;
struct SubscriptionResult {
    QJsonArray nodes;
    QJsonObject metadata;
    QString error;
    int skipped{};
    explicit operator bool() const { return error.isEmpty() && !nodes.isEmpty(); }
};
SubscriptionResult parseSubscription(const QByteArray&, const QMap<QString, QString>& headers = {});
QJsonObject profileObject(const struct Profile&);
QString nodeIdentity(const QJsonObject&);
bool validSubscriptionUrl(const QString&);
}
