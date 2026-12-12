#include "GameLibrary.hpp"
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QDeadlineTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <algorithm>

namespace netch {
namespace {
constexpr int gameLimit = 2048;
QString canonical(const QString& path) {
    if (path.isEmpty()) return {};
    const QFileInfo f(QDir::fromNativeSeparators(path));
    const auto c = f.canonicalFilePath();
    return QDir::cleanPath(c.isEmpty() ? f.absoluteFilePath() : c);
}
QString key(const QString& path) { return QDir::fromNativeSeparators(path).toCaseFolded(); }
bool samePath(const QString& a, const QString& b) { return !a.isEmpty() && !b.isEmpty() && key(a) == key(b); }
bool below(const QString& path, const QString& directory) { return !path.isEmpty() && !directory.isEmpty() && key(path).startsWith(key(directory) + '/'); }
QString identity(const QString& value) {
    return QString::fromLatin1(QCryptographicHash::hash(value.toCaseFolded().toUtf8(), QCryptographicHash::Sha256).toHex());
}
QString simple(QString s) { s = s.toCaseFolded(); s.remove(QRegularExpression("[^\\p{L}\\p{N}]")); return s; }
bool portableExecutable(const QString& path) {
    QFile f(path);
    if (QFileInfo(path).suffix().compare("exe", Qt::CaseInsensitive) != 0 || !f.open(QIODevice::ReadOnly)) return false;
    const auto header = f.read(64);
    if (header.size() != 64 || header.left(2) != "MZ") return false;
    quint32 offset = 0;
    for (int i = 0; i < 4; ++i) offset |= quint32(uchar(header[60 + i])) << (8 * i);
    return offset >= 64 && offset <= 4 * 1024 * 1024 && f.seek(offset) && f.read(4) == QByteArray("PE\0\0", 4);
}
QByteArray readSmall(const QString& path, qsizetype max = 1024 * 1024) {
    QFile f(path); if (!f.open(QIODevice::ReadOnly) || f.size() > max) return {};
    return f.read(max + 1);
}
// Valve text KeyValues: quoted/unquoted tokens, escapes, braces and // comments.
// This deliberately does not parse Steam's binary appinfo or execute launch options.
class Vdf {
public:
    explicit Vdf(QString s) : text_(std::move(s)) {}
    QJsonObject read() { auto v = object(0, false); return ok_ ? v : QJsonObject{}; }
private:
    QString token() {
        while (pos_ < text_.size()) {
            if (text_[pos_].isSpace() || text_[pos_] == QChar(0xfeff)) { ++pos_; continue; }
            if (text_.mid(pos_, 2) == "//") { const auto end = text_.indexOf('\n', pos_); pos_ = end < 0 ? text_.size() : end + 1; continue; }
            break;
        }
        if (pos_ >= text_.size()) return {};
        const auto first = text_[pos_++];
        if (first == '{' || first == '}') return QString(first);
        QString result;
        if (first == '"') {
            while (pos_ < text_.size()) {
                auto c = text_[pos_++];
                if (c == '"') return result;
                if (c == '\\' && pos_ < text_.size()) {
                    const auto next = text_[pos_];
                    if (next == '\\' || next == '"') { c = next; ++pos_; }
                }
                result += c;
            }
            ok_ = false; return {};
        }
        result += first;
        while (pos_ < text_.size() && !text_[pos_].isSpace() && text_[pos_] != '{' && text_[pos_] != '}') result += text_[pos_++];
        return result;
    }
    QJsonObject object(int depth, bool nested) {
        QJsonObject o;
        if (depth > 24) { ok_ = false; return {}; }
        while (ok_) {
            const auto k = token().toLower();
            if (k.isEmpty()) { if (nested) ok_ = false; return o; }
            if (k == "}") { if (!nested) ok_ = false; return o; }
            if (k == "{" || --budget_ < 0 || o.contains(k)) { ok_ = false; return {}; }
            const auto v = token();
            if (v == "{") o[k] = object(depth + 1, true);
            else if (v == "}") { ok_ = false; return {}; }
            else o[k] = v;
        }
        return o;
    }
    QString text_; qsizetype pos_{}; int budget_{100000}; bool ok_{true};
};

struct KnownGame { QStringList names, exes, ruleHints; };
const QList<KnownGame>& knownGames() {
    static const QList<KnownGame> values{
        {{"Battlefield 1", "战地1"}, {"bf1.exe"}, {"Battlefield", "战地"}},
        {{"Battlefield V", "战地5"}, {"bfv.exe"}, {"Battlefield", "战地"}},
        {{"Battlefield 4", "战地4"}, {"bf4.exe"}, {"Battlefield", "战地"}},
        {{"Battlefield 2042", "战地2042"}, {"bf2042.exe"}, {"Battlefield", "战地"}},
        {{"Grand Theft Auto V", "GTA V", "GTA5"}, {"GTA5.exe", "GTA5_Enhanced.exe"}, {"Grand Theft Auto V"}},
        {{"Red Dead Redemption 2", "荒野大镖客2"}, {"RDR2.exe"}, {"Red Dead"}},
        {{"PUBG", "PlayerUnknown's Battlegrounds", "绝地求生"}, {"TslGame.exe"}, {"PUBG", "Battlegrounds"}},
        {{"Counter-Strike 2", "Counter-Strike Global Offensive", "反恐精英2"}, {"cs2.exe"}, {"Counter-Strike", "CS2"}},
        {{"Apex Legends", "Apex英雄"}, {"r5apex.exe", "r5apex_dx12.exe"}, {"Apex"}},
        {{"Rainbow Six Siege", "彩虹六号"}, {"RainbowSix.exe", "RainbowSix_Vulkan.exe"}, {"Rainbow Six Siege"}},
        {{"VALORANT", "无畏契约"}, {"VALORANT-Win64-Shipping.exe"}, {"Valorant"}},
        {{"League of Legends", "英雄联盟"}, {"League of Legends.exe"}, {"League of Legends"}},
        {{"Dota 2", "刀塔2"}, {"dota2.exe"}, {"Dota"}},
        {{"Fortnite", "堡垒之夜"}, {"FortniteClient-Win64-Shipping.exe"}, {"Fortnite"}},
        {{"Overwatch", "守望先锋"}, {"Overwatch.exe"}, {"Overwatch"}},
        {{"World of Warcraft", "魔兽世界"}, {"Wow.exe", "WowClassic.exe"}, {"Warcraft"}},
        {{"Diablo IV", "暗黑破坏神IV"}, {"Diablo IV.exe"}, {"Diablo"}},
        {{"Escape from Tarkov", "逃离塔科夫"}, {"EscapeFromTarkov.exe"}, {"Escape From Tarkov"}},
        {{"Genshin Impact", "原神"}, {"GenshinImpact.exe", "YuanShen.exe"}, {"Genshin"}},
        {{"Honkai Star Rail", "崩坏星穹铁道"}, {"StarRail.exe"}, {"Star Rail"}},
        {{"Zenless Zone Zero", "绝区零"}, {"ZenlessZoneZero.exe"}, {"Zenless"}},
        {{"Delta Force", "三角洲行动"}, {"DeltaForceClient-Win64-Shipping.exe"}, {"Delta Force"}},
        {{"NARAKA", "永劫无间"}, {"NarakaBladepoint.exe"}, {"NARAKA"}},
        {{"Minecraft"}, {"Minecraft.Windows.exe"}, {"Minecraft"}}
    }; return values;
}
const KnownGame* known(const QString& name, const QString& exe = {}) {
    const auto normalized = simple(name);
    for (const auto& game : knownGames()) {
        if (game.exes.contains(QFileInfo(exe).fileName(), Qt::CaseInsensitive)) return &game;
        for (const auto& alias : game.names) if (normalized.contains(simple(alias))) return &game;
    }
    return nullptr;
}
struct Rule { QString name, path, content; };
QList<Rule> rules(const QString& modeDirectory) {
    QList<Rule> result;
    QDirIterator it(modeDirectory + "/Game", {"*.txt", "*.json"}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext() && result.size() < 256) {
        const auto path = it.next();
        result.append({QFileInfo(path).completeBaseName(), path, QString::fromUtf8(readSmall(path))});
    }
    return result;
}
void associateRule(QJsonObject& game, const QList<Rule>& catalog) {
    const auto exe = QFileInfo(game["executable"].toString()).fileName();
    const auto name = game["name"].toString(); const auto* metadata = known(name, exe);
    int best = 0;
    game["ruleName"] = QString{}; game["rulePath"] = QString{};
    for (const auto& r : catalog) {
        int score = 0;
        if (!exe.isEmpty() && r.content.contains(exe, Qt::CaseInsensitive)) score = 100;
        if (!simple(name).isEmpty() && simple(r.name) == simple(name)) score = qMax(score, 90);
        if (metadata) for (const auto& hint : metadata->ruleHints) if (r.name.contains(hint, Qt::CaseInsensitive)) score = qMax(score, 70);
        if (score > best) { best = score; game["ruleName"] = r.name; game["rulePath"] = r.path; }
    }
}
QString findExecutable(const QString& directory, const QString& name, bool& limited, const QDeadlineTimer& deadline) {
    struct Candidate { QString path; int score; };
    QList<Candidate> found;
    QList<QPair<QString, int>> queue{{directory, 0}};
    const auto* metadata = known(name);
    if (metadata) for (const auto& suffix : {"", "/game/bin/win64", "/TslGame/Binaries/Win64", "/Binaries/Win64", "/live", "/_retail_", "/_classic_"}) {
        for (const auto& exe : metadata->exes) {
            const auto candidate = canonical(directory + QLatin1String(suffix) + "/" + exe);
            if (deadline.hasExpired()) { limited = true; return {}; }
            if (below(candidate, directory) && portableExecutable(candidate)) return candidate;
        }
    }
    int entries = 0;
    const QRegularExpression auxiliary("unins|uninstall|setup|redist|crash|updat|anticheat|battleye|dxsetup|vcredist|vc_redist", QRegularExpression::CaseInsensitiveOption);
    const QSet<QString> excluded{"_commonredist", "__installer", "redist", "redistributables", "node_modules", ".egstore", "support", "cef", "tools"};
    for (qsizetype pos = 0; pos < queue.size(); ++pos) {
        const auto [path, depth] = queue[pos];
        QDirIterator it(path, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
        while (it.hasNext()) {
            if (++entries > 4000 || deadline.hasExpired()) { limited = true; return {}; }
            it.next(); const auto info = it.fileInfo();
            if (info.isDir()) {
                if (depth < 4 && !info.isJunction() && !excluded.contains(info.fileName().toLower())) queue.append({info.absoluteFilePath(), depth + 1});
            } else if (info.suffix().compare("exe", Qt::CaseInsensitive) == 0 && !auxiliary.match(info.fileName()).hasMatch()) {
                int score = metadata && metadata->exes.contains(info.fileName(), Qt::CaseInsensitive) ? 1000 : 0;
                if (simple(info.completeBaseName()) == simple(name)) score += 100;
                if (info.fileName().contains("shipping", Qt::CaseInsensitive)) score += 10;
                if (score >= 100) {
                    const auto candidate = canonical(info.absoluteFilePath());
                    if (below(candidate, directory) && portableExecutable(candidate)) return candidate;
                }
                found.append({canonical(info.absoluteFilePath()), score});
            }
        }
    }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.score != b.score ? a.score > b.score : a.path < b.path; });
    if (found.isEmpty() || (found.size() > 1 && (found[0].score == 0 || found[0].score == found[1].score))) return {};
    return below(found[0].path, directory) && portableExecutable(found[0].path) ? found[0].path : QString{};
}
QPair<QString, QString> findSteamArtwork(const QStringList& cacheDirs, const QString& appId) {
    if (appId.isEmpty()) return {};
    QString coverPath, iconPath;
    const auto pickFirstExisting = [](const QStringList& candidates) -> QString {
        for (const auto& candidate : candidates) {
            const auto c = canonical(candidate);
            if (!c.isEmpty() && QFileInfo(c).isFile()) return c;
        }
        return {};
    };
    for (const auto& cacheDir : cacheDirs) {
        if (coverPath.isEmpty()) {
            coverPath = pickFirstExisting({
                cacheDir + "/" + appId + "_library_600x900.jpg",
                cacheDir + "/" + appId + "_library_600x900.png",
                cacheDir + "/" + appId + "/library_600x900.jpg",
                cacheDir + "/" + appId + "/library_600x900.png",
                cacheDir + "/" + appId + "_library_capsule.jpg",
                cacheDir + "/" + appId + "/library_capsule.jpg",
                cacheDir + "/" + appId + "_header.jpg",
                cacheDir + "/" + appId + "/header.jpg"
            });
        }
        if (iconPath.isEmpty()) {
            iconPath = pickFirstExisting({
                cacheDir + "/" + appId + "_icon.jpg",
                cacheDir + "/" + appId + "_icon.png",
                cacheDir + "/" + appId + "/icon.jpg",
                cacheDir + "/" + appId + "/icon.png"
            });
        }
        const QDir sub(cacheDir + "/" + appId);
        if ((coverPath.isEmpty() || iconPath.isEmpty()) && sub.exists()) {
            const auto entries = sub.entryInfoList(QStringList{"*.jpg", "*.png"}, QDir::Files);
            QString fallbackCapsule, fallbackHeader;
            int checked = 0;
            for (const auto& info : entries) {
                if (++checked > 32) break;
                const auto fileName = info.fileName().toLower();
                if (coverPath.isEmpty()) {
                    if (fileName.contains("library_600x900")) coverPath = canonical(info.absoluteFilePath());
                    else if (fallbackCapsule.isEmpty() && fileName.contains("library_capsule")) fallbackCapsule = canonical(info.absoluteFilePath());
                    else if (fallbackHeader.isEmpty() && fileName.contains("header")) fallbackHeader = canonical(info.absoluteFilePath());
                }
                if (iconPath.isEmpty() && fileName.contains("icon")) {
                    iconPath = canonical(info.absoluteFilePath());
                }
            }
            if (coverPath.isEmpty()) coverPath = !fallbackCapsule.isEmpty() ? fallbackCapsule : fallbackHeader;
        }
        if (!coverPath.isEmpty() && !iconPath.isEmpty()) break;
    }
    return {coverPath, iconPath};
}
QJsonObject makeGame(QString id, QString name, QString source, QString dir, QString exe, const QList<Rule>& catalog,
                   QString appId = {}, QString coverPath = {}, QString iconPath = {}) {
    QJsonObject game{{"id", identity(id)}, {"scanId", identity(id)}, {"name", name.left(256)}, {"source", source}, {"installDir", dir}, {"executable", exe}, {"available", true}, {"verified", true}, {"manual", false}};
    if (!appId.isEmpty()) game["appId"] = appId;
    if (!coverPath.isEmpty()) game["coverPath"] = coverPath;
    if (!iconPath.isEmpty()) game["iconPath"] = iconPath;
    associateRule(game, catalog); return game;
}
bool duplicate(const QJsonObject& a, const QJsonObject& b) {
    if (a["id"] == b["id"] || samePath(a["installDir"].toString(), b["installDir"].toString()) || samePath(a["executable"].toString(), b["executable"].toString())) return true;
    // Explicit selection of an exe inside a recognized game's directory binds it
    // to that game rather than creating another entry for its Binaries subfolder.
    if (a["manual"].toBool() && below(a["executable"].toString(), b["installDir"].toString())) return true;
    if (b["manual"].toBool() && below(b["executable"].toString(), a["installDir"].toString())) return true;
    return false;
}
}

GameScanSources systemGameSources() {
    GameScanSources sources;
#ifdef Q_OS_WIN
    for (const auto& registry : {"HKEY_CURRENT_USER\\Software\\Valve\\Steam", "HKEY_LOCAL_MACHINE\\SOFTWARE\\Valve\\Steam", "HKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\Valve\\Steam"}) {
        QSettings settings(QString::fromLatin1(registry), QSettings::NativeFormat);
        for (const auto& value : {"SteamPath", "InstallPath"}) {
            const auto path = settings.value(QLatin1String(value)).toString(); if (!path.isEmpty()) sources.steamRoots.append(path);
        }
    }
    for (const auto& env : {"ProgramFiles(x86)", "ProgramFiles"}) {
        const auto path = qEnvironmentVariable(env); if (!path.isEmpty()) sources.steamRoots.append(path + "/Steam");
    }
    const auto programData = qEnvironmentVariable("ProgramData");
    if (!programData.isEmpty()) sources.epicManifestDirectories.append(programData + "/Epic/EpicGamesLauncher/Data/Manifests");
    for (const auto& registry : {"HKEY_CURRENT_USER\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall",
        "HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall", "HKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall"}) {
        QSettings settings(QString::fromLatin1(registry), QSettings::NativeFormat);
        const auto groups = settings.childGroups();
        int count = 0;
        for (const auto& group : groups) {
            if (++count > 4096) break;
            settings.beginGroup(group);
            const auto name = settings.value("DisplayName").toString();
            if (known(name) && !name.contains(QRegularExpression("dedicated server|sdk|redistributable", QRegularExpression::CaseInsensitiveOption))) {
                sources.registeredGames.append(QJsonObject{{"name", name}, {"installDir", settings.value("InstallLocation").toString()}, {"displayIcon", settings.value("DisplayIcon").toString()}});
            }
            settings.endGroup();
        }
    }
    QSet<QString> seenGogIds;
    for (const auto& registry : {"HKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\GOG.com\\Games", "HKEY_LOCAL_MACHINE\\SOFTWARE\\GOG.com\\Games"}) {
        QSettings settings(QString::fromLatin1(registry), QSettings::NativeFormat);
        const auto groups = settings.childGroups();
        int count = 0;
        for (const auto& group : groups) {
            if (++count > 4096) break;
            settings.beginGroup(group);
            const auto gameId = settings.value("gameID", group).toString().trimmed();
            const auto name = settings.value("gameName").toString().trimmed();
            const auto dir = settings.value("path").toString().trimmed();
            const auto exe = settings.value("exe").toString().trimmed();
            settings.endGroup();
            if (!name.isEmpty() && (!dir.isEmpty() || !exe.isEmpty()) && !seenGogIds.contains(gameId)) {
                seenGogIds.insert(gameId);
                sources.gogGames.append(QJsonObject{{"gameId", gameId}, {"name", name}, {"installDir", dir}, {"exe", exe}});
            }
        }
    }
#endif
    return sources;
}
GameScanResult scanInstalledGames(const GameScanSources& sources, const QString& modeDirectory, const QJsonArray& existing) {
    GameScanResult result;
    const QDeadlineTimer deadline(20000);
    const auto catalog = rules(modeDirectory);
    for (const auto& v : existing) {
        if (deadline.hasExpired()) { result.limited = true; break; }
        const auto g = v.toObject(); const auto exe = g["executable"].toString(), dir = g["installDir"].toString();
        result.availability[g["id"].toString()] = !exe.isEmpty() ? QFileInfo(exe).isFile() : !dir.isEmpty() && QFileInfo(dir).isDir();
    }
    auto add = [&](QJsonObject game) {
        for (const auto& v : result.games) if (duplicate(v.toObject(), game)) return;
        if (result.games.size() >= gameLimit) { result.limited = true; return; }
        result.games.append(game);
    };
    QSet<QString> libraries;
    QStringList steamCacheDirs;
    const auto addCacheDir = [&](const QString& root) {
        const auto cache = canonical(root + "/appcache/librarycache");
        if (!cache.isEmpty() && QFileInfo(cache).isDir() && !steamCacheDirs.contains(cache))
            steamCacheDirs.append(cache);
    };
    for (const auto& rootPath : sources.steamRoots) {
        if (deadline.hasExpired()) { result.limited = true; break; }
        const auto root = canonical(rootPath);
        addCacheDir(root);
        if (!QDir(root + "/steamapps").exists()) continue;
        libraries.insert(root);
        for (const auto& suffix : {"/steamapps/libraryfolders.vdf", "/config/libraryfolders.vdf"}) {
            const auto bytes = readSmall(root + suffix); if (bytes.isEmpty()) continue;
            const auto folders = Vdf(QString::fromUtf8(bytes)).read()["libraryfolders"].toObject();
            for (auto i = folders.begin(); i != folders.end(); ++i) {
                bool numeric = false; i.key().toUInt(&numeric); if (!numeric) continue;
                const auto path = i.value().isObject() ? i.value().toObject()["path"].toString() : i.value().toString();
                const auto absolute = canonical(path);
                if (!path.isEmpty() && QDir(absolute + "/steamapps").exists() && libraries.size() < 64) libraries.insert(absolute);
            }
        }
    }
    auto libraryList = libraries.values(); std::sort(libraryList.begin(), libraryList.end());
    for (const auto& library : libraryList) addCacheDir(library);
    for (const auto& library : libraryList) {
        QDirIterator it(library + "/steamapps", {"appmanifest_*.acf"}, QDir::Files);
        int count = 0;
        while (it.hasNext()) {
            if (++count > 4096 || deadline.hasExpired()) { result.limited = true; break; }
            const auto path = it.next();
            const auto state = Vdf(QString::fromUtf8(readSmall(path))).read()["appstate"].toObject();
            const auto appId = state["appid"].toString(); bool validId{}; const auto number = appId.toULongLong(&validId);
            const auto name = state["name"].toString(); const auto folder = state["installdir"].toString();
            const auto flags = state["stateflags"].toString().toUInt();
            if (!validId || number == 0 || number == 228980 || name.isEmpty() || folder.isEmpty() || !(flags & 4)) continue;
            if (QFileInfo(path).completeBaseName() != "appmanifest_" + appId || QDir::isAbsolutePath(folder)) continue;
            const auto common = canonical(library + "/steamapps/common");
            const auto directory = canonical(common + "/" + folder);
            if (!below(directory, common) || !QFileInfo(directory).isDir()) continue;
            const auto exe = findExecutable(directory, name, result.limited, deadline);
            const auto [coverPath, iconPath] = findSteamArtwork(steamCacheDirs, appId);
            add(makeGame("steam:" + appId, name, "Steam", directory, exe, catalog, appId, coverPath, iconPath));
        }
    }
    for (const auto& directory : sources.epicManifestDirectories) {
        QDirIterator it(directory, {"*.item"}, QDir::Files);
        int count = 0;
        while (it.hasNext()) {
            if (++count > 4096 || deadline.hasExpired()) { result.limited = true; break; }
            const auto item = QJsonDocument::fromJson(readSmall(it.next())).object();
            const auto name = item["DisplayName"].toString(), appId = item["AppName"].toString();
            const auto rawDir = item["InstallLocation"].toString(), relativeExe = QDir::fromNativeSeparators(item["LaunchExecutable"].toString());
            if (name.isEmpty() || appId.isEmpty() || rawDir.isEmpty() || item["bIsIncompleteInstall"].toBool() || relativeExe.isEmpty() || QDir::isAbsolutePath(relativeExe)) continue;
            const auto dir = canonical(rawDir), exe = canonical(dir + "/" + relativeExe);
            if (!QFileInfo(dir).isDir() || !below(exe, dir) || !portableExecutable(exe)) continue;
            add(makeGame("epic:" + appId, name, "Epic", dir, exe, catalog, appId));
        }
    }
    for (const auto& v : sources.gogGames) {
        if (deadline.hasExpired()) { result.limited = true; break; }
        const auto record = v.toObject();
        const auto name = record["name"].toString().trimmed();
        const auto gameId = record["gameId"].toString().trimmed();
        if (name.isEmpty()) continue;
        auto rawDir = record["installDir"].toString().trimmed();
        auto rawExe = QDir::fromNativeSeparators(record["exe"].toString().trimmed());
        if (rawDir.isEmpty() && !rawExe.isEmpty() && QDir::isAbsolutePath(rawExe)) rawDir = QFileInfo(rawExe).absolutePath();
        const auto dir = canonical(rawDir);
        if (dir.isEmpty() || !QFileInfo(dir).isDir()) continue;
        QString exe;
        if (!rawExe.isEmpty()) {
            const auto candidate = QDir::isAbsolutePath(rawExe) ? canonical(rawExe) : canonical(dir + "/" + rawExe);
            if (below(candidate, dir) && portableExecutable(candidate)) exe = candidate;
        }
        if (exe.isEmpty()) exe = findExecutable(dir, name, result.limited, deadline);
        if (exe.isEmpty()) continue;
        add(makeGame("gog:" + (gameId.isEmpty() ? key(dir) : gameId), name, "GOG", dir, exe, catalog, gameId));
    }
    for (const auto& v : sources.registeredGames) {
        if (deadline.hasExpired()) { result.limited = true; break; }
        const auto record = v.toObject(); const auto name = record["name"].toString();
        if (!known(name)) continue;
        auto icon = record["displayIcon"].toString().trimmed();
        if (icon.startsWith('"')) icon = icon.section('"', 1, 1);
        else icon.remove(QRegularExpression(",-?\\d+$"));
        auto dir = record["installDir"].toString();
        if (dir.isEmpty() && portableExecutable(icon)) dir = QFileInfo(icon).absolutePath();
        if (dir.isEmpty()) continue;
        dir = canonical(dir); if (!QFileInfo(dir).isDir()) continue;
        QString exe;
        if (below(canonical(icon), dir) && portableExecutable(icon) && known(name)->exes.contains(QFileInfo(icon).fileName(), Qt::CaseInsensitive)) exe = canonical(icon);
        else exe = findExecutable(dir, name, result.limited, deadline);
        // Registry entries often survive uninstall. Require an actual game exe.
        if (exe.isEmpty()) continue;
        add(makeGame("installed:" + key(dir), name, QStringLiteral("Windows 安装记录"), dir, exe, catalog));
    }
    QList<QJsonObject> sorted; for (const auto& v : result.games) sorted.append(v.toObject());
    std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a["name"].toString().localeAwareCompare(b["name"].toString()) < 0; });
    result.games = {}; for (const auto& g : sorted) result.games.append(g);
    if (result.limited) result.warnings.append(QStringLiteral("部分目录达到扫描预算，可手动指定游戏主程序"));
    return result;
}
GameResult manualGame(const QString& executable, const QString& name, const QString& modeDirectory) {
    const auto path = canonical(executable);
    if (!portableExecutable(path)) return {{}, QStringLiteral("请选择存在且有效的 Windows 游戏 .exe 程序")};
    const auto directory = QFileInfo(path).absolutePath();
    auto game = makeGame("manual:" + key(path), name.trimmed().isEmpty() ? QFileInfo(path).completeBaseName() : name.trimmed(),
        QStringLiteral("手动添加"), directory, path, rules(modeDirectory));
    game["manual"] = true; game["customName"] = game.value("name");
    return {game, {}};
}

QString GameLibrary::load() {
    QFile f(path_); if (!f.exists()) return {};
    if (!f.open(QIODevice::ReadOnly) || f.size() > 8 * 1024 * 1024) return QStringLiteral("游戏库读取失败或超过上限");
    QJsonParseError error; const auto o = QJsonDocument::fromJson(f.readAll(), &error).object();
    if (error.error != QJsonParseError::NoError || o["version"].toInt() != 1 || !o["games"].isArray() || o["games"].toArray().size() > gameLimit || o["hidden"].toArray().size() > 4096)
        return QStringLiteral("游戏库格式无效，原文件已保留");
    QSet<QString> ids;
    for (const auto& v : o["games"].toArray()) {
        const auto g = v.toObject(); const auto id = g["id"].toString();
        if (id.isEmpty() || ids.contains(id) || g["name"].toString().isEmpty() || g["installDir"].toString().isEmpty()) return QStringLiteral("游戏库条目无效，原文件已保留");
        ids.insert(id);
    }
    games_ = o["games"].toArray(); hidden_ = o["hidden"].toArray(); selected_ = o["selected"].toString();
    for (qsizetype i = 0; i < games_.size(); ++i) { auto game = games_[i].toObject(); game["verified"] = false; games_[i] = game; }
    if (!ids.contains(selected_)) selected_ = games_.isEmpty() ? QString{} : games_[0].toObject()["id"].toString();
    return {};
}
QJsonObject GameLibrary::selectedGame() const {
    for (const auto& v : games_) if (v.toObject()["id"].toString() == selected_) return v.toObject();
    return {};
}
QString GameLibrary::commit(QJsonArray games, QJsonArray hidden, QString selected) {
    bool found = false; for (const auto& v : games) if (v.toObject()["id"].toString() == selected) { found = true; break; }
    if (!found) selected = games.isEmpty() ? QString{} : games[0].toObject()["id"].toString();
    const auto data = QJsonDocument(QJsonObject{{"version", 1}, {"games", games}, {"hidden", hidden}, {"selected", selected}}).toJson(QJsonDocument::Compact);
    if (games.size() > gameLimit || hidden.size() > 4096 || data.size() > 8 * 1024 * 1024) return QStringLiteral("游戏库达到容量上限");
    if (!QDir().mkpath(QFileInfo(path_).absolutePath())) return QStringLiteral("无法创建游戏库目录");
    QSaveFile f(path_); if (!f.open(QIODevice::WriteOnly)) return QStringLiteral("无法保存游戏库");
    if (f.write(data) != data.size() || !f.commit()) return QStringLiteral("游戏库保存失败，原数据已保留");
    games_ = std::move(games); hidden_ = std::move(hidden); selected_ = std::move(selected); return {};
}
QString GameLibrary::mergeScan(const GameScanResult& result) {
    auto games = games_;
    for (qsizetype i = 0; i < games.size(); ++i) {
        auto g = games[i].toObject(); const auto id = g["id"].toString();
        if (result.availability.contains(id)) { g["available"] = result.availability[id]; g["verified"] = true; }
        games[i] = g;
    }
    for (const auto& v : result.games) {
        auto game = v.toObject(); if (hidden_.contains(game["id"])) continue;
        bool found = false;
        for (qsizetype i = 0; i < games.size(); ++i) {
            const auto previous = games[i].toObject();
            if (!duplicate(previous, game)) continue;
            game["id"] = previous["id"];
            if (!previous["customName"].toString().isEmpty()) { game["customName"] = previous["customName"]; game["name"] = previous["customName"]; }
            if (previous["manual"].toBool() && below(previous["executable"].toString(), game["installDir"].toString()) && result.availability[previous["id"].toString()].toBool()) {
                game["executable"] = previous["executable"]; game["manual"] = true;
            }
            if (game["appId"].toString().isEmpty() && !previous["appId"].toString().isEmpty()) game["appId"] = previous["appId"];
            if (game["coverPath"].toString().isEmpty() && !previous["coverPath"].toString().isEmpty()) game["coverPath"] = previous["coverPath"];
            if (game["iconPath"].toString().isEmpty() && !previous["iconPath"].toString().isEmpty()) game["iconPath"] = previous["iconPath"];
            games[i] = game; found = true; break;
        }
        if (!found) games.append(game);
    }
    return commit(games, hidden_, selected_);
}
QString GameLibrary::add(const GameResult& result) {
    if (!result) return result.error.isEmpty() ? QStringLiteral("游戏条目无效") : result.error;
    auto games = games_;
    auto game = result.game;
    for (qsizetype i = 0; i < games.size(); ++i) {
        const auto previous = games[i].toObject(); if (!duplicate(previous, game)) continue;
        const auto id = previous["id"].toString();
        auto merged = previous; merged["name"] = game["name"]; merged["customName"] = game["name"];
        merged["executable"] = game["executable"]; merged["manual"] = true; merged["available"] = true; merged["verified"] = true;
        merged["ruleName"] = game["ruleName"]; merged["rulePath"] = game["rulePath"]; games[i] = merged;
        return commit(games, hidden_, id);
    }
    games.append(game); return commit(games, hidden_, game["id"].toString());
}
QString GameLibrary::updateGame(const QString& id, const QString& name, const QString& executable, const QString& modeDirectory) {
    auto games = games_;
    for (qsizetype i = 0; i < games.size(); ++i) {
        auto game = games[i].toObject();
        if (game["id"].toString() != id) continue;
        const auto trimmedName = name.trimmed().left(256);
        const auto trimmedExe = executable.trimmed();
        if (trimmedName.isEmpty() && trimmedExe.isEmpty())
            return QStringLiteral("请填写游戏名称或选择主程序");
        if (!trimmedExe.isEmpty()) {
            const auto path = canonical(trimmedExe);
            if (!portableExecutable(path))
                return QStringLiteral("请选择存在且有效的 Windows 游戏 .exe 程序");
            if (!samePath(game["executable"].toString(), path))
                game.remove("iconPath");
            game["executable"] = path;
            if (game["installDir"].toString().isEmpty() || !below(path, game["installDir"].toString()))
                game["installDir"] = QFileInfo(path).absolutePath();
            game["manual"] = true;
            game["available"] = true;
            game["verified"] = true;
        }
        if (!trimmedName.isEmpty()) {
            game["name"] = trimmedName;
            game["customName"] = trimmedName;
        }
        if (!modeDirectory.isEmpty())
            associateRule(game, rules(modeDirectory));
        games[i] = game;
        return commit(games, hidden_, selected_);
    }
    return QStringLiteral("游戏不存在");
}
QString GameLibrary::remove(const QString& id) {
    auto games = games_; auto hidden = hidden_;
    for (qsizetype i = 0; i < games.size(); ++i) {
        const auto game = games[i].toObject(); if (game["id"].toString() != id) continue;
        const auto scanId = game.value("scanId").toString(id);
        if (game["source"].toString() != QStringLiteral("手动添加") && !hidden.contains(scanId)) hidden.append(scanId);
        games.removeAt(i); return commit(games, hidden, selected_);
    }
    return QStringLiteral("游戏不存在");
}
QString GameLibrary::select(const QString& id) {
    for (const auto& v : games_) if (v.toObject()["id"].toString() == id) return commit(games_, hidden_, id);
    return QStringLiteral("游戏不存在");
}
}
