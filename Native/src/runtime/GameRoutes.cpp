#include "GameRoutes.hpp"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>

namespace netch {
namespace {
QString nameKey(QString name) {
    static const QRegularExpression separators("[^\\p{L}\\p{N}]");
    return name.toCaseFolded().remove(separators);
}
QString subnetKey(const QString& value) {
    const auto [network, prefix] = QHostAddress::parseSubnet(value);
    if (network.isNull() || prefix < 1 || !value.contains('/')) return {};
    return network.toString() + "/" + QString::number(prefix);
}

QString outboundTag(const QString& action) {
    if (action == "proxy") return "proxy";
    if (action == "direct") return "game-direct";
    return {};
}

}

GameRoutes parseGameRoutePolicy(const QByteArray& data) {
    if (data.size() > 256 * 1024) return {{}, QStringLiteral("游戏分流规则超过 256 KiB")};
    const auto invalid = [](qsizetype index) {
        return GameRoutes{{}, QStringLiteral("游戏分流规则第 %1 项无效").arg(index + 1)};
    };
    const auto root = QJsonDocument::fromJson(data).object();
    GameRoutes result;
    result.fallback = outboundTag(root.value("fallback").toString());
    const auto rules = root.value("rules").toArray();
    for (auto it = root.begin(); it != root.end(); ++it) {
        if (it.key() != "version" && it.key() != "fallback" && it.key() != "rules" &&
            it.key() != "name" && it.key() != "description")
            return {{}, QStringLiteral("游戏分流文件包含不支持的字段：%1").arg(it.key())};
    }
    if (root.value("version") != QJsonValue(1) ||
        result.fallback.isEmpty() || rules.isEmpty() || rules.size() > 256)
        return {{}, QStringLiteral("游戏分流文件需要 version 1、fallback 和 1 至 256 条 rules")};
    static const QRegularExpression portSyntax(R"(^([0-9]{1,5})(?:-([0-9]{1,5}))?$)");
    for (qsizetype index = 0; index < rules.size(); ++index) {
        const auto rule = rules[index].toObject();
        const auto tag = outboundTag(rule.value("action").toString());
        if (tag.isEmpty()) return invalid(index);
        QJsonObject output;
        for (auto it = rule.begin(); it != rule.end(); ++it) {
            if (it.key() == "action") continue;
            if (it.key() == "network") {
                const auto network = it.value().toString();
                if (network != "tcp" && network != "udp") return invalid(index);
                output["network"] = network;
                continue;
            }
            if (it.key() != "cidrs" && it.key() != "ports") return invalid(index);
            const auto list = it.value().toArray();
            if (list.isEmpty() || list.size() > 4096) return invalid(index);
            QJsonArray values;
            for (const auto& value : list) {
                if (it.key() == "cidrs") {
                    const auto subnet = subnetKey(value.toString());
                    if (subnet.isEmpty()) return invalid(index);
                    values.append(subnet);
                } else {
                    const auto match = portSyntax.match(value.toString());
                    if (!match.hasMatch()) return invalid(index);
                    const auto first = match.captured(1).toInt();
                    const auto last = match.captured(2).isEmpty() ? first : match.captured(2).toInt();
                    if (first < 1 || last < first || last > 65535) return invalid(index);
                    values.append(QStringLiteral("%1:%2").arg(first).arg(last));
                }
            }
            output[it.key() == "cidrs" ? "ip_cidr" : "port_range"] = values;
        }
        if (output.isEmpty()) return invalid(index);
        output["action"] = "route";
        output["outbound"] = tag;
        result.rules.append(output);
    }
    return result;
}

QString findGameRoutes(const QString& modeDirectory, const QString& name, const QString& executable) {
    const QDir directory(modeDirectory + "/TUNTAP");
    const auto title = nameKey(name);
    const auto exe = QFileInfo(executable).fileName().toLower();
    QString preset;
    if (exe == "cs2.exe" || exe == "csgo.exe" || title == "counterstrike2" || title == "cs2")
        preset = "Counter-Strike Global Offensive -UU-.txt";
    else if (exe == "tslgame.exe" || title == "pubg" || title == "pubgbattlegrounds" || title == QStringLiteral("绝地求生"))
        preset = "PlayerUnknown's Battlegrounds - UU.txt";
    else if (exe == "gta5.exe" || exe == "gta5_enhanced.exe" || title == "gtav" || title == "gta5" ||
             title == "grandtheftautovlegacy" || title == "grandtheftautovenhanced")
        preset = "Grand Theft Auto V - UU.txt";

    if (!preset.isEmpty() && directory.exists(preset)) return directory.absoluteFilePath(preset);
    static const QRegularExpression suffix(R"(\s*-\s*(?:UU|Tencent)\s*-?$)", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression regionTag(R"(\s*\([^)]*\)\s*$)");
    QString fallbackMatch;
    for (const auto& file : directory.entryList({"*.txt"}, QDir::Files | QDir::NoSymLinks)) {
        auto stem = QFileInfo(file).completeBaseName();
        const auto match = suffix.match(stem);
        if (match.hasMatch())
            stem = stem.left(match.capturedStart());
        if (!title.isEmpty() && nameKey(stem) == title)
            return directory.absoluteFilePath(file);
        const auto baseStem = QString(stem).remove(regionTag);
        if (fallbackMatch.isEmpty() && !title.isEmpty() && nameKey(baseStem) == title)
            fallbackMatch = directory.absoluteFilePath(file);
    }
    return fallbackMatch;
}

GameRoutes readGameRoutes(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 256 * 1024)
        return {{}, QStringLiteral("无法读取游戏网段规则，或文件超过 256 KiB")};
    const auto data = file.read(256 * 1024 + 1);
    if (data.size() > 256 * 1024) return {{}, QStringLiteral("游戏网段规则超过 256 KiB")};
    if (QFileInfo(path).suffix().compare("json", Qt::CaseInsensitive) == 0) return parseGameRoutePolicy(data);
    QJsonArray routes;
    QSet<QString> seen;
    int lineNumber = 0;
    for (auto line : QString::fromUtf8(data).split('\n')) {
        ++lineNumber;
        if (line.startsWith(QChar::ByteOrderMark)) line.remove(0, 1);
        line = line.section('#', 0, 0).trimmed();
        if (line.isEmpty()) continue;
        const auto subnet = subnetKey(line);
        if (subnet.isEmpty())
            return {{}, QStringLiteral("游戏网段规则第 %1 行无效").arg(lineNumber)};
        if (seen.contains(subnet)) continue;
        if (routes.size() >= 4096) return {{}, QStringLiteral("游戏网段规则超过 4096 条")};
        routes.append(subnet);
        seen.insert(subnet);
    }
    if (routes.isEmpty()) return {{}, QStringLiteral("游戏网段规则为空")};
    return {routes, {}};
}
}
