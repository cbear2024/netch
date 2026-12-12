#pragma once
#include "Subscription.hpp"

namespace netch {
// Kept separate from the legacy settings. Every mutation is atomic and rolls back
// in memory if the disk commit fails, including selection and group replacement.
class SubscriptionStore {
public:
    explicit SubscriptionStore(QString path) : path_(std::move(path)) {}
    QString load();
    QJsonArray groups() const { return groups_; }
    QString selected() const { return selected_; }
    QJsonObject selectedProfile() const;
    QString add(QString name, QString url, QString userAgent, const SubscriptionResult&, bool manual = false);
    QString appendManual(const SubscriptionResult&, qsizetype& added);
    QString replace(const QString& id, const SubscriptionResult&);
    QString remove(const QString& id);
    QString select(const QString& id);
private:
    QString commit(QJsonArray, QString selection);
    QString normalizeSelection(const QJsonArray&, const QString&) const;
    QString path_, selected_;
    QJsonArray groups_;
};
}
