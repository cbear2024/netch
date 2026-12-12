#pragma once
#include <QJsonArray>
#include <QString>

namespace netch {
QString findGameRoutes(const QString& modeDirectory, const QString& name, const QString& executable);
struct GameRoutes {
    QJsonArray networks;
    QString error;
    QJsonArray rules{};
    QString fallback{};
};
GameRoutes readGameRoutes(const QString& path);
GameRoutes parseGameRoutePolicy(const QByteArray& data);
}
