#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>

namespace netch {
struct GameScanSources {
    QStringList steamRoots;
    QStringList epicManifestDirectories;
    QJsonArray registeredGames;
    QJsonArray gogGames;
};
struct GameScanResult {
    QJsonArray games;
    QJsonObject availability;
    QStringList warnings;
    bool limited{};
};
struct GameResult {
    QJsonObject game;
    QString error;
    explicit operator bool() const { return error.isEmpty() && !game.isEmpty(); }
};
GameScanSources systemGameSources();
GameScanResult scanInstalledGames(const GameScanSources&, const QString& modeDirectory, const QJsonArray& existing = {});
GameResult manualGame(const QString& executable, const QString& name, const QString& modeDirectory);

class GameLibrary {
public:
    explicit GameLibrary(QString path) : path_(std::move(path)) {}
    QString load();
    QJsonArray games() const { return games_; }
    QString selectedId() const { return selected_; }
    QJsonObject selectedGame() const;
    QString mergeScan(const GameScanResult&);
    QString add(const GameResult&);
    QString updateGame(const QString& id, const QString& name, const QString& executable, const QString& modeDirectory = {});
    QString remove(const QString& id);
    QString select(const QString& id);
private:
    QString commit(QJsonArray, QJsonArray hidden, QString selected);
    QString path_, selected_;
    QJsonArray games_, hidden_;
};
}
