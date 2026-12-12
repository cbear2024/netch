#pragma once
#include <QStringList>

namespace netch {
struct GameProcessSources {
    QStringList steam, ea, rockstar, epic, riot, ubisoft, battlenet, gog, vanguard, easyAntiCheat, battleye;
};
GameProcessSources installedGameProcessSources();
QStringList platformProcessPaths(const GameProcessSources& sources);
QStringList gameProcessPaths(const QString& primary, const QString& installDirectory,
                            const QString& platform, const GameProcessSources& sources,
                            bool includeAllPlatforms = false);
bool excludedGameProcess(const QString& path);
QString excludedGameProcessRule();
}
