#include "GameLibrary.hpp"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>

namespace {
bool write(const QString& path, const QByteArray& data) {
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) return false;
    QFile f(path); return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}
bool pe(const QString& path) {
    QByteArray bytes(68, '\0'); bytes[0] = 'M'; bytes[1] = 'Z'; bytes[60] = 64; bytes.replace(64, 4, QByteArray("PE\0\0", 4)); return write(path, bytes);
}
QByteArray manifest(const QString& id, const QString& name, const QString& folder, const QString& flags = "4") {
    return QString("\"AppState\" { \"appid\" \"%1\" \"name\" \"%2\" \"installdir\" \"%3\" \"StateFlags\" \"%4\" }").arg(id, name, folder, flags).toUtf8();
}
}
class GameLibraryTests : public QObject {
    Q_OBJECT
private slots:
    void steamMultipleLibrariesAndRules() {
        QTemporaryDir d; QVERIFY(d.isValid());
        const auto steam = d.filePath("Steam"), extra = d.filePath(QStringLiteral("另一个磁盘库"));
        QVERIFY(pe(steam + "/steamapps/common/Counter-Strike Global Offensive/game/bin/win64/cs2.exe"));
        QVERIFY(pe(extra + "/steamapps/common/GTA V/GTA5.exe"));
        QVERIFY(write(steam + "/steamapps/appmanifest_730.acf", manifest("730", "Counter-Strike 2", "Counter-Strike Global Offensive")));
        QVERIFY(write(extra + "/steamapps/appmanifest_271590.acf", manifest("271590", "Grand Theft Auto V", "GTA V")));
        QVERIFY(write(steam + "/steamapps/libraryfolders.vdf", QString("// modern\n\"libraryfolders\" { \"0\" {\"path\" \"%1\"} \"1\" {\"path\" \"%2\"} }").arg(steam, extra).toUtf8()));
        QVERIFY(write(steam + "/config/libraryfolders.vdf", QString("libraryfolders { 1 \"%1\" }").arg(extra).toUtf8()));
        QVERIFY(write(d.filePath("mode/Game/CS2.txt"), "# CS2\ncs2.exe\n"));
        QVERIFY(write(steam + "/steamapps/appmanifest_2.acf", manifest("2", "Downloading", "downloading", "1024")));
        QVERIFY(QDir().mkpath(steam + "/steamapps/common/downloading"));
        QVERIFY(write(steam + "/steamapps/appmanifest_3.acf", manifest("3", "Uninstalled", "missing")));
        QVERIFY(write(steam + "/steamapps/appmanifest_4.acf", manifest("4", "Escape", "../../../outside")));
        QVERIFY(QDir().mkpath(d.filePath("outside")));
        QVERIFY(write(steam + "/steamapps/appmanifest_228980.acf", manifest("228980", "Steamworks Common Redistributables", "GTA V")));
        QVERIFY(write(steam + "/steamapps/appmanifest_999.acf", manifest("730", "Wrong manifest ID", "GTA V")));
        QVERIFY(write(steam + "/steamapps/appmanifest_5.acf", "\"AppState\" { \"appid\" \"5\" { broken"));
        netch::GameScanSources sources{{steam, steam}, {}, {}};
        const auto r = netch::scanInstalledGames(sources, d.filePath("mode"));
        QCOMPARE(r.games.size(), 2); QVERIFY(!r.limited);
        QCOMPARE(r.games[0].toObject()["name"].toString(), "Counter-Strike 2");
        QVERIFY(r.games[0].toObject()["executable"].toString().endsWith("cs2.exe"));
        QCOMPARE(r.games[0].toObject()["ruleName"].toString(), "CS2");
        QCOMPARE(r.games[1].toObject()["source"].toString(), "Steam");
    }
    void epicAndRegisteredGames() {
        QTemporaryDir d; QVERIFY(d.isValid());
        const auto epic = d.filePath("Epic/Manifests"), game = d.filePath("Installed Game");
        QVERIFY(pe(game + "/Binaries/Win64/Game-Win64-Shipping.exe"));
        const QJsonObject item{{"AppName", "fixture"}, {"DisplayName", QStringLiteral("本地测试游戏")}, {"InstallLocation", game}, {"LaunchExecutable", "Binaries/Win64/Game-Win64-Shipping.exe"}, {"bIsIncompleteInstall", false}};
        QVERIFY(write(epic + "/complete.item", QJsonDocument(item).toJson()));
        auto incomplete = item; incomplete["AppName"] = "incomplete"; incomplete["bIsIncompleteInstall"] = true;
        QVERIFY(write(epic + "/incomplete.item", QJsonDocument(incomplete).toJson()));
        auto escaped = item; escaped["AppName"] = "escape"; escaped["LaunchExecutable"] = "../outside.exe";
        QVERIFY(pe(d.filePath("outside.exe"))); QVERIFY(write(epic + "/escape.item", QJsonDocument(escaped).toJson()));
        const auto bf = d.filePath("EA/Battlefield 1"); QVERIFY(pe(bf + "/bf1.exe"));
        netch::GameScanSources sources{{}, {epic}, QJsonArray{
            QJsonObject{{"name", "Battlefield 1"}, {"installDir", bf}, {"displayIcon", "\"" + bf + "/bf1.exe\",0"}},
            QJsonObject{{"name", "WeChat"}, {"installDir", game}},
            QJsonObject{{"name", "Battlefield V"}, {"installDir", d.filePath("Missing")}}}};
        const auto r = netch::scanInstalledGames(sources, {});
        QCOMPARE(r.games.size(), 2); QCOMPARE(r.games[0].toObject()["name"].toString(), "Battlefield 1");
        QVERIFY(r.games[0].toObject()["executable"].toString().endsWith("bf1.exe"));
        QCOMPARE(r.games[1].toObject()["source"].toString(), "Epic");
    }
    void manualValidationPersistenceAndDuplicates() {
        QTemporaryDir d; QVERIFY(d.isValid());
        const auto exe = d.filePath("game/Binaries/game.exe"); QVERIFY(pe(exe));
        const auto manual = netch::manualGame(exe, QStringLiteral("我的游戏"), {}); QVERIFY2(bool(manual), qPrintable(manual.error));
        QCOMPARE(manual.game["name"].toString(), QStringLiteral("我的游戏"));
        QCOMPARE(manual.game["customName"].toString(), QStringLiteral("我的游戏"));
        netch::GameLibrary library(d.filePath("games.json")); QVERIFY(library.load().isEmpty());
        QVERIFY(library.add(manual).isEmpty()); const auto selected = library.selectedId();
        QVERIFY(library.add(manual).isEmpty()); QCOMPARE(library.games().size(), 1);
        auto automatic = manual.game; automatic["id"] = "steam-id"; automatic["scanId"] = "steam-id"; automatic["source"] = "Steam";
        automatic["installDir"] = d.filePath("game"); automatic["manual"] = false; automatic["name"] = "Platform Name";
        QVERIFY(library.mergeScan({QJsonArray{automatic}, {{selected, true}}, {}, false}).isEmpty());
        QCOMPARE(library.games().size(), 1); QCOMPARE(library.selectedId(), selected);
        QCOMPARE(library.selectedGame()["name"].toString(), QStringLiteral("我的游戏"));
        netch::GameLibrary loaded(d.filePath("games.json")); QVERIFY(loaded.load().isEmpty());
        QCOMPARE(loaded.selectedId(), selected); QVERIFY(!loaded.selectedGame()["verified"].toBool());
        QVERIFY(loaded.mergeScan({{}, {{selected, false}}, {}, false}).isEmpty()); QVERIFY(!loaded.selectedGame()["available"].toBool());
        QVERIFY(loaded.selectedGame()["verified"].toBool());
        QVERIFY(loaded.remove(selected).isEmpty()); QVERIFY(loaded.games().isEmpty());
        QVERIFY(loaded.mergeScan({QJsonArray{automatic}, {}, {}, false}).isEmpty()); QVERIFY(loaded.games().isEmpty());
        // Manual re-add remains possible after excluding an auto-detected entry.
        QVERIFY(loaded.add(manual).isEmpty()); QCOMPARE(loaded.games().size(), 1);
        QVERIFY(!netch::manualGame(d.filePath("missing.exe"), {}, {}));
        QVERIFY(write(d.filePath("fake.exe"), "not a Windows executable")); QVERIFY(!netch::manualGame(d.filePath("fake.exe"), {}, {}));
        QVERIFY(write(d.filePath("script.bat"), "echo no")); QVERIFY(!netch::manualGame(d.filePath("script.bat"), {}, {}));
        netch::GameLibrary unwritable(d.path()); QVERIFY(!unwritable.add(manual).isEmpty()); QVERIFY(unwritable.games().isEmpty());
    }
    void movedGameKeepsSelectionAndManualName() {
        QTemporaryDir d; QVERIFY(d.isValid());
        const auto exe = d.filePath("old/game.exe"); QVERIFY(pe(exe));
        netch::GameLibrary library(d.filePath("games.json"));
        auto game = netch::manualGame(exe, "My Name", {}).game;
        game["id"] = "steam-id"; game["scanId"] = "steam-id"; game["source"] = "Steam"; game["manual"] = false;
        QVERIFY(library.mergeScan({QJsonArray{game}, {}, {}, false}).isEmpty());
        const auto newExe = d.filePath("new/game.exe"); QVERIFY(pe(newExe));
        game["installDir"] = d.filePath("new"); game["executable"] = newExe; game["name"] = "Publisher Name";
        QVERIFY(library.mergeScan({QJsonArray{game}, {}, {}, false}).isEmpty());
        QCOMPARE(library.selectedId(), "steam-id"); QCOMPARE(library.games().size(), 1); QCOMPARE(library.selectedGame()["name"].toString(), "My Name");
        QCOMPARE(library.selectedGame()["executable"].toString(), newExe);
    }
    void malformedStoreIsPreserved() {
        QTemporaryDir d; QVERIFY(d.isValid()); const auto path = d.filePath("games.json");
        QVERIFY(write(path, "invalid")); netch::GameLibrary library(path); QVERIFY(!library.load().isEmpty());
        QFile file(path); QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(), "invalid");
    }
};
QTEST_GUILESS_MAIN(GameLibraryTests)
#include "GameLibraryTests.moc"
