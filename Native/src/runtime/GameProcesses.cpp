#include "GameProcesses.hpp"
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSettings>
#include <QSet>

namespace netch {
namespace {
const QSet<QString>& excludedNames() {
    static const QSet<QString> names{
        "chrome.exe", "msedge.exe", "firefox.exe", "brave.exe", "opera.exe", "vivaldi.exe", "browser.exe",
        "360se.exe", "360chrome.exe", "sogouexplorer.exe", "qqbrowser.exe",
        "thunder.exe", "thunderplatform.exe", "xunlei.exe", "qbittorrent.exe", "bittorrent.exe", "utorrent.exe",
        "aria2c.exe", "idman.exe", "fdm.exe", "transmission-qt.exe", "obs32.exe", "obs64.exe",
        "streamlabs desktop.exe", "streamlabs obs.exe", "xsplit.core.exe", "douyinlive.exe", "ffmpeg.exe",
        "baidunetdisk.exe", "baidunetdiskhost.exe", "motrix.exe", "ndm.exe",
        "crashpad_handler.exe", "unitycrashhandler64.exe", "unitycrashhandler32.exe", "werfault.exe", "werfaultsecure.exe",
        "netch.exe", "netchworker.exe", "netchgamescan.exe", "netchlatency.exe",
        "netchsubscription.exe", "netchsoui.exe", "netch_worker.exe", "netch_desktop.exe", "sing-box.exe"
    };
    return names;
}
QString pathKey(QString path) { return QDir::fromNativeSeparators(path).toCaseFolded(); }
bool within(const QString& path, const QString& directory) {
    return !directory.isEmpty() && pathKey(path).startsWith(pathKey(directory) + '/');
}
#ifdef Q_OS_WIN
QString serviceImage(const QString& name) {
    QSettings key("HKEY_LOCAL_MACHINE\\SYSTEM\\CurrentControlSet\\Services\\" + name, QSettings::NativeFormat);
    const auto value = key.value("ImagePath").toString().trimmed();
    static const QRegularExpression exe(R"(^"?([A-Za-z]:[\\/].*?\.exe)(?:"|\s|$))", QRegularExpression::CaseInsensitiveOption);
    const auto match = exe.match(value);
    return match.hasMatch() ? match.captured(1) : QString{};
}
void appendSteamRoot(QStringList& steam, const QString& root) {
    if (root.isEmpty()) return;
    steam.append(root + "/steam.exe");
    steam.append(root + "/steamwebhelper.exe");
    steam.append(root + "/bin/cef/cef.win7x64/steamwebhelper.exe");
    steam.append(root + "/bin/cef/cef.win7/steamwebhelper.exe");
    steam.append(root + "/GameOverlayUI.exe");
    steam.append(root + "/GameOverlayUI64.exe");
    steam.append(root + "/bin/steamservice.exe");
}
void appendEpicRoot(QStringList& epic, const QString& root) {
    if (root.isEmpty()) return;
    epic.append(root + "/Portal/Binaries/Win64/EpicGamesLauncher.exe");
    epic.append(root + "/Portal/Binaries/Win32/EpicGamesLauncher.exe");
    epic.append(root + "/Portal/Binaries/Win64/EpicWebHelper.exe");
    epic.append(root + "/Portal/Binaries/Win32/EpicWebHelper.exe");
    epic.append(root + "/Portal/Extras/Overlay/EOSOverlayRenderer-Win64-Shipping.exe");
    epic.append(root + "/Portal/Extras/Overlay/EOSOverlayRenderer-Win32-Shipping.exe");
}
#endif
}
bool excludedGameProcess(const QString& path) {
    return excludedNames().contains(QFileInfo(QDir::fromNativeSeparators(path)).fileName().toLower());
}
QString excludedGameProcessRule() {
    QStringList names;
    for (const auto& name : excludedNames()) names.append(QRegularExpression::escape(name));
    names.sort();
    return "(^|[\\\\/])(" + names.join('|') + ")$";
}
GameProcessSources installedGameProcessSources() {
    GameProcessSources sources;
#ifdef Q_OS_WIN
    for (const auto* key : {"HKEY_CURRENT_USER\\Software\\Valve\\Steam", "HKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\Valve\\Steam"}) {
        QSettings registry(QString::fromLatin1(key), QSettings::NativeFormat);
        for (const auto* field : {"SteamPath", "InstallPath"})
            appendSteamRoot(sources.steam, registry.value(QLatin1String(field)).toString());
    }
    for (const auto* key : {"HKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\Ubisoft\\Launcher", "HKEY_LOCAL_MACHINE\\SOFTWARE\\Ubisoft\\Launcher"}) {
        QSettings registry(QString::fromLatin1(key), QSettings::NativeFormat);
        const auto dir = registry.value("InstallDir").toString();
        if (!dir.isEmpty()) {
            sources.ubisoft.append(dir + "/UbisoftConnect.exe");
            sources.ubisoft.append(dir + "/upc.exe");
            sources.ubisoft.append(dir + "/UplayWebCore.exe");
        }
    }
    for (const auto* key : {"HKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\GOG.com\\GalaxyClient\\paths", "HKEY_LOCAL_MACHINE\\SOFTWARE\\GOG.com\\GalaxyClient\\paths"}) {
        QSettings registry(QString::fromLatin1(key), QSettings::NativeFormat);
        const auto dir = registry.value("client").toString();
        if (!dir.isEmpty()) {
            sources.gog.append(dir + "/GalaxyClient.exe");
            sources.gog.append(dir + "/GalaxyClient Helper.exe");
        }
    }
    for (const auto* variable : {"ProgramFiles", "ProgramFiles(x86)"}) {
        const auto root = qEnvironmentVariable(variable);
        if (root.isEmpty()) continue;
        appendSteamRoot(sources.steam, root + "/Steam");
        appendEpicRoot(sources.epic, root + "/Epic Games/Launcher");
        for (const auto* exe : {"EADesktop.exe", "EALauncher.exe", "EABackgroundService.exe", "EACefSubProcess.exe"})
            sources.ea.append(root + "/Electronic Arts/EA Desktop/EA Desktop/" + exe);
        for (const auto* exe : {"Launcher.exe", "LauncherPatcher.exe", "RockstarService.exe"})
            sources.rockstar.append(root + "/Rockstar Games/Launcher/" + exe);
        sources.rockstar.append(root + "/Rockstar Games/Social Club/SocialClubHelper.exe");
        for (const auto* exe : {"UbisoftConnect.exe", "upc.exe", "UplayWebCore.exe"})
            sources.ubisoft.append(root + "/Ubisoft/Ubisoft Game Launcher/" + exe);
        for (const auto* exe : {"Battle.net.exe", "Battle.net Launcher.exe"})
            sources.battlenet.append(root + "/Battle.net/" + exe);
        sources.gog.append(root + "/GOG Galaxy/GalaxyClient.exe");
        sources.gog.append(root + "/GOG Galaxy/GalaxyClient Helper.exe");
        sources.vanguard.append(root + "/Riot Vanguard/vgtray.exe");
        sources.easyAntiCheat.append(root + "/EasyAntiCheat_EOS/EasyAntiCheat_EOS.exe");
        sources.easyAntiCheat.append(root + "/EasyAntiCheat/EasyAntiCheat.exe");
        sources.battleye.append(root + "/Common Files/BattlEye/BEService.exe");
    }
    const auto programData = qEnvironmentVariable("ProgramData");
    if (!programData.isEmpty()) sources.battlenet.append(programData + "/Battle.net/Agent/Agent.exe");
    const auto drive = qEnvironmentVariable("SystemDrive");
    if (!drive.isEmpty()) {
        sources.riot.append(drive + "/Riot Games/Riot Client/RiotClientServices.exe");
        sources.riot.append(drive + "/Riot Games/Riot Client/UX/RiotClientUx.exe");
        sources.riot.append(drive + "/Riot Games/Riot Client/UX/RiotClientUxRender.exe");
    }
    sources.vanguard.append(serviceImage("vgc"));
    sources.ea.append(serviceImage("EABackgroundService"));
    sources.easyAntiCheat.append(serviceImage("EasyAntiCheat"));
    sources.easyAntiCheat.append(serviceImage("EasyAntiCheat_EOS"));
    sources.battleye.append(serviceImage("BEService"));
#endif
    return sources;
}

QStringList gameProcessPaths(const QString& primary, const QString& installDirectory,
                            const QString& platform, const GameProcessSources& sources,
                            bool includeAllPlatforms) {
    QStringList paths;
    QSet<QString> seen;
    const auto append = [&](const QString& value, const QString& root = {}) {
        const QFileInfo info(value);
        const auto path = info.canonicalFilePath();
        if (paths.size() >= 64 || !info.isFile() || path.isEmpty() || excludedGameProcess(path) ||
            info.suffix().compare("exe", Qt::CaseInsensitive) != 0 || (!root.isEmpty() && !within(path, root))) return;
        const auto key = pathKey(path);
        if (!seen.contains(key)) { seen.insert(key); paths.append(path); }
    };
    append(primary);
    if (paths.isEmpty()) return paths;
    const auto primaryPath = paths.first();
    const auto name = QFileInfo(primaryPath).fileName().toLower();
    const auto platformName = platform.toLower();
    auto root = QFileInfo(installDirectory).canonicalFilePath();
    if (!within(primaryPath, root)) root = QFileInfo(primaryPath).absolutePath();
    // An overly broad or unverified root must not enroll neighboring games.
    if (QDir(root).isRoot() || pathKey(root).endsWith("/steamapps/common")) return paths;
    bool eac = false, battleye = false;
    const QRegularExpression easy(R"(^(EasyAntiCheat(?:_EOS)?|start_protected_game)\.exe$)", QRegularExpression::CaseInsensitiveOption);
    const QRegularExpression battle(R"(^(BEService(?:_x64)?|BattlEye|GTA5_BE|TslGame_BE|EscapeFromTarkov_BE|DayZ_BE)\.exe$)",
                                   QRegularExpression::CaseInsensitiveOption);
    const QSet<QString> launchers{"launcher.exe", "playgtav.exe", "gtavlauncher.exe", "execpubg.exe", "tslgame_be.exe"};
    const QSet<QString> assetDirectories{"content", "paks", "pak", "assets", "textures", "video", "movies", "downloads", "_commonredist"};
    QList<QPair<QString, int>> queue{{root, 0}};
    int entries = 0;
    for (qsizetype i = 0; i < queue.size() && entries < 6000 && paths.size() < 64; ++i) {
        const auto [folder, depth] = queue[i];
        QDirIterator files(folder, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
        while (files.hasNext() && entries < 6000 && paths.size() < 64) {
            ++entries;
            files.next();
            const auto info = files.fileInfo();
            const auto base = info.fileName().toLower();
            if (info.isDir()) {
                if (info.isJunction() || assetDirectories.contains(base) || !within(info.canonicalFilePath(), root)) continue;
                if (base == "easyanticheat") eac = true;
                if (base == "battleye") battleye = true;
                if (depth < 4) queue.append({info.absoluteFilePath(), depth + 1});
            } else if (easy.match(base).hasMatch()) {
                eac = true;
                append(info.filePath(), root);
            } else if (battle.match(base).hasMatch()) {
                battleye = true;
                append(info.filePath(), root);
            } else if (launchers.contains(base) && (depth == 0 || info.absolutePath() == QFileInfo(primaryPath).absolutePath())) {
                append(info.filePath(), root);
            }
        }
    }
    const auto addKnown = [&](const QStringList& candidates, const QSet<QString>& names) {
        for (const auto& candidate : candidates)
            if (names.contains(QFileInfo(QDir::fromNativeSeparators(candidate)).fileName().toLower())) append(candidate);
    };
    const QSet<QString> steamNames{"steam.exe", "steamwebhelper.exe", "gameoverlayui.exe", "gameoverlayui64.exe", "steamservice.exe"};
    const QSet<QString> eaNames{"eadesktop.exe", "ealauncher.exe", "eabackgroundservice.exe", "eacefsubprocess.exe"};
    const QSet<QString> rockstarNames{"launcher.exe", "launcherpatcher.exe", "rockstarservice.exe", "socialclubhelper.exe"};
    const QSet<QString> epicNames{"epicgameslauncher.exe", "epicwebhelper.exe", "eosoverlayrenderer-win64-shipping.exe", "eosoverlayrenderer-win32-shipping.exe"};
    const QSet<QString> riotNames{"riotclientservices.exe", "riotclientux.exe", "riotclientuxrender.exe"};
    const QSet<QString> ubisoftNames{"ubisoftconnect.exe", "upc.exe", "uplaywebcore.exe"};
    const QSet<QString> battlenetNames{"battle.net.exe", "battle.net launcher.exe", "agent.exe"};
    const QSet<QString> gogNames{"galaxyclient.exe", "galaxyclient helper.exe"};

    if (includeAllPlatforms || platformName == "steam" || pathKey(root).contains("/steamapps/common/"))
        addKnown(sources.steam, steamNames);
    if (includeAllPlatforms || name == "bf1.exe" || name == "bfv.exe" || name == "bf2042.exe" || name == "bf4.exe" ||
        platformName == "ea" || platformName == "ea app")
        addKnown(sources.ea, eaNames);
    if (includeAllPlatforms || name == "gta5.exe" || name == "gta5_enhanced.exe" || name == "rdr2.exe")
        addKnown(sources.rockstar, rockstarNames);
    if (includeAllPlatforms || platformName == "epic")
        addKnown(sources.epic, epicNames);
    if (includeAllPlatforms || name == "valorant-win64-shipping.exe" || name == "league of legends.exe" || platformName == "riot") {
        addKnown(sources.riot, riotNames);
        if (name == "valorant-win64-shipping.exe" || name == "league of legends.exe" || platformName == "riot")
            addKnown(sources.vanguard, {"vgtray.exe", "vgc.exe"});
    }
    if (includeAllPlatforms || platformName == "ubisoft")
        addKnown(sources.ubisoft, ubisoftNames);
    if (includeAllPlatforms || platformName == "battle.net" || name == "overwatch.exe" || name == "wow.exe" || name == "wowclassic.exe" || name == "diablo iv.exe")
        addKnown(sources.battlenet, battlenetNames);
    if (includeAllPlatforms || platformName == "gog")
        addKnown(sources.gog, gogNames);
    if (eac) addKnown(sources.easyAntiCheat, {"easyanticheat.exe", "easyanticheat_eos.exe"});
    if (battleye) addKnown(sources.battleye, {"beservice.exe", "beservice_x64.exe"});
    return paths;
}

QStringList platformProcessPaths(const GameProcessSources& sources) {
    QStringList paths;
    QSet<QString> seen;
    const auto append = [&](const QString& value) {
        const QFileInfo info(value);
        const auto path = info.canonicalFilePath();
        if (paths.size() >= 64 || !info.isFile() || path.isEmpty() || excludedGameProcess(path) ||
            info.suffix().compare("exe", Qt::CaseInsensitive) != 0)
            return;
        const auto key = pathKey(path);
        if (!seen.contains(key)) { seen.insert(key); paths.append(path); }
    };
    for (const auto* list : {&sources.steam, &sources.ea, &sources.rockstar, &sources.epic,
                             &sources.riot, &sources.ubisoft, &sources.battlenet, &sources.gog}) {
        for (const auto& candidate : *list)
            append(candidate);
    }
    return paths;
}
}
