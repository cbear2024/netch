#include "GameLibrary.hpp"
#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <cstdio>

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QFile input; input.open(stdin, QIODevice::ReadOnly);
    const auto command = input.readLine(1024 * 1024 + 1);
    QJsonParseError parseError; const auto request = QJsonDocument::fromJson(command, &parseError).object();
    QJsonObject output;
    if (command.size() > 1024 * 1024 || !command.endsWith('\n') || parseError.error != QJsonParseError::NoError) output["error"] = QStringLiteral("游戏扫描请求无效");
    else if (request["action"].toString() == "add") {
        const auto result = netch::manualGame(request["executable"].toString(), request["name"].toString(), request["modeDirectory"].toString());
        output = {{"game", result.game}, {"error", result.error}};
    } else if (request["action"].toString() == "scan") {
        const auto result = netch::scanInstalledGames(netch::systemGameSources(), request["modeDirectory"].toString(), request["existing"].toArray());
        output = {{"games", result.games}, {"availability", result.availability}, {"warnings", QJsonArray::fromStringList(result.warnings)}, {"limited", result.limited}};
    } else output["error"] = QStringLiteral("未知游戏扫描命令");
    const auto data = QJsonDocument(output).toJson(QJsonDocument::Compact);
    if (data.size() > 8 * 1024 * 1024) output = {{"error", QStringLiteral("游戏扫描结果超过上限")}};
    const auto response = QJsonDocument(output).toJson(QJsonDocument::Compact);
    std::fwrite(response.constData(), 1, size_t(response.size()), stdout); std::fflush(stdout);
    return output["error"].toString().isEmpty() ? 0 : 1;
}
