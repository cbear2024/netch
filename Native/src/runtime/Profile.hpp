#pragma once
#include "netch/Protocol.hpp"
#include "GameRoutes.hpp"
#include <QJsonObject>
#include <QJsonArray>
#include <QString>

namespace netch {
struct Profile {
    QString name;
    Protocol protocol{Protocol::Direct};
    QJsonObject outbound;
};
struct ProfileResult {
    Profile profile;
    QString error;
    explicit operator bool() const { return error.isEmpty(); }
};
ProfileResult readProfile(const QString& path);
enum class ProfileUse { Connect, Catalog };
ProfileResult parseProfile(const QJsonObject& object, ProfileUse use = ProfileUse::Connect);
QJsonArray normalizeHysteriaPorts(const QString& ranges);
QJsonObject singBoxConfig(const Profile&, quint16 localPort, const GameRoutes& gameRoutes = {});
QJsonObject describeProfileMetadata(const QJsonObject& object);
QJsonObject protocolCatalog();
}
