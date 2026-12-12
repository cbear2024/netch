#include "Profile.hpp"
#include "GameRoutes.hpp"
#include "GameProcesses.hpp"
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTest>
#include <regex>

class RuntimeTests : public QObject {
    Q_OBJECT
private slots:
    void gameScopeOnlyEnrollsAssociatedPrograms() {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QVERIFY(QDir(directory.path()).mkpath("game/BattlEye"));
        QVERIFY(QDir(directory.path()).mkpath("platform"));
        const auto create = [&](const QString& path) {
            QFile f(directory.filePath(path)); return f.open(QIODevice::WriteOnly);
        };
        for (const auto* path : {"game/bf1.exe", "game/Launcher.exe", "game/chrome.exe",
                                 "game/BattlEye/BEService.exe", "platform/steam.exe", "platform/steamwebhelper.exe",
                                 "platform/EADesktop.exe", "platform/EpicGamesLauncher.exe", "platform/EpicWebHelper.exe",
                                 "platform/UbisoftConnect.exe", "platform/Battle.net.exe",
                                 "platform/vgtray.exe", "platform/BEService_x64.exe", "platform/EasyAntiCheat.exe"})
            QVERIFY(create(QLatin1String(path)));
        const auto game = directory.filePath("game");
        const auto platform = directory.filePath("platform");
        const netch::GameProcessSources sources{{platform + "/steam.exe", platform + "/steamwebhelper.exe"},
            {platform + "/EADesktop.exe"}, {},
            {platform + "/EpicGamesLauncher.exe", platform + "/EpicWebHelper.exe"}, {},
            {platform + "/UbisoftConnect.exe"}, {platform + "/Battle.net.exe"}, {},
            {platform + "/vgtray.exe"}, {platform + "/EasyAntiCheat.exe"}, {platform + "/BEService_x64.exe"}};
        const auto paths = netch::gameProcessPaths(game + "/bf1.exe", game, "Steam", sources);
        QSet<QString> names;
        for (const auto& path : paths) names.insert(QFileInfo(path).fileName());
        QCOMPARE(names, (QSet<QString>{"bf1.exe", "Launcher.exe", "BEService.exe", "steam.exe", "steamwebhelper.exe", "EADesktop.exe", "BEService_x64.exe"}));
        const auto withAllPlatforms = netch::gameProcessPaths(game + "/bf1.exe", game, "Steam", sources, true);
        QSet<QString> allNames;
        for (const auto& path : withAllPlatforms) allNames.insert(QFileInfo(path).fileName());
        QVERIFY(allNames.contains("steamwebhelper.exe"));
        QVERIFY(allNames.contains("EpicGamesLauncher.exe"));
        QVERIFY(allNames.contains("EpicWebHelper.exe"));
        QVERIFY(allNames.contains("UbisoftConnect.exe"));
        QVERIFY(allNames.contains("Battle.net.exe"));
        QVERIFY(!allNames.contains("vgtray.exe"));
        QVERIFY(netch::gameProcessPaths(game + "/chrome.exe", game, "Steam", sources).isEmpty());
        const std::wregex bypass(netch::excludedGameProcessRule().toStdWString(), std::regex::icase);
        QVERIFY(std::regex_search(LR"(C:\Programs\CHROME.EXE)", bypass));
        QVERIFY(std::regex_search(L"C:/Programs/Streamlabs Desktop.exe", bypass));
        QVERIFY(std::regex_search(LR"(C:\Games\crashpad_handler.exe)", bypass));
        QVERIFY(std::regex_search(LR"(C:\Downloads\motrix.exe)", bypass));
        QVERIFY(!std::regex_search(LR"(C:\Program Files (x86)\Steam\bin\cef\cef.win7x64\steamwebhelper.exe)", bypass));
        QVERIFY(!std::regex_search(LR"(C:\Games\mychrome.exe)", bypass));
        const auto platformOnly = netch::platformProcessPaths(sources);
        QSet<QString> platformOnlyNames;
        for (const auto& p : platformOnly) platformOnlyNames.insert(QFileInfo(p).fileName());
        QCOMPARE(platformOnlyNames, (QSet<QString>{"steam.exe", "steamwebhelper.exe", "EADesktop.exe",
            "EpicGamesLauncher.exe", "EpicWebHelper.exe", "UbisoftConnect.exe", "Battle.net.exe"}));
    }
    void gameRoutesMatchDestinations() {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QVERIFY(QDir(directory.path()).mkdir("TUNTAP"));
        const auto path = directory.filePath("TUNTAP/Counter-Strike Global Offensive -UU-.txt");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("# Fixture\r\n203.0.113.55/24\r\n203.0.113.0/24\r\n2001:db8::/32\r\n");
        file.close();
        QCOMPARE(netch::findGameRoutes(directory.path(), "Counter-Strike 2", {}), path);
        QVERIFY(netch::findGameRoutes(directory.path(), "Battlefield 1", {}).isEmpty());
        const auto tencentPath = directory.filePath("TUNTAP/Battlefield V - Tencent.txt");
        QFile tencentFile(tencentPath);
        QVERIFY(tencentFile.open(QIODevice::WriteOnly));
        tencentFile.write("203.0.113.0/24\n");
        tencentFile.close();
        QCOMPARE(netch::findGameRoutes(directory.path(), "Battlefield V", {}), tencentPath);
        const auto regionPath = directory.filePath("TUNTAP/Escape From Tarkov (HK) - UU.txt");
        QFile regionFile(regionPath);
        QVERIFY(regionFile.open(QIODevice::WriteOnly));
        regionFile.write("203.0.113.0/24\n");
        regionFile.close();
        QCOMPARE(netch::findGameRoutes(directory.path(), "Escape From Tarkov", {}), regionPath);
        const auto routes = netch::readGameRoutes(path);
        QVERIFY2(routes.error.isEmpty(), qPrintable(routes.error));
        QCOMPARE(routes.networks, (QJsonArray{"203.0.113.0/24", "2001:db8::/32"}));
        const auto profile = netch::parseProfile({{"protocol", "direct"}, {"outbound", QJsonObject{{"type", "direct"}}}});
        const auto cfg = netch::singBoxConfig(profile.profile, 17890, routes);
        const auto outbounds = cfg["outbounds"].toArray();
        QCOMPARE(outbounds.size(), 2);
        QCOMPARE(outbounds[1].toObject()["tag"].toString(), "game-direct");
        QCOMPARE(outbounds[1].toObject()["tcp_keep_alive"].toString(), "1m");
        QCOMPARE(outbounds[1].toObject()["tcp_keep_alive_interval"].toString(), "15s");
        const auto route = cfg["route"].toObject();
        QCOMPARE(route["final"].toString(), "game-direct");
        const auto rule = route["rules"].toArray()[0].toObject();
        QCOMPARE(rule["ip_cidr"].toArray(), routes.networks);
        QCOMPARE(rule["outbound"].toString(), "proxy");
        QVERIFY(file.open(QIODevice::Append));
        file.write("0.0.0.0/0\n"); file.close();
        QVERIFY(!netch::readGameRoutes(path).error.isEmpty());
    }
    void gamePolicyChecksOrderAndFields() {
        const auto policy = netch::parseGameRoutePolicy(R"({"version":1,"fallback":"proxy","rules":[
          {"network":"udp","cidrs":["203.0.113.3/24"],"ports":["27000-27050"],"action":"direct"},
          {"network":"tcp","ports":["443"],"action":"proxy"}]})");
        QVERIFY2(policy.error.isEmpty(), qPrintable(policy.error));
        QCOMPARE(policy.fallback, "proxy");
        const auto first = policy.rules[0].toObject();
        QCOMPARE(first["network"].toString(), "udp");
        QCOMPARE(first["ip_cidr"].toArray(), QJsonArray{"203.0.113.0/24"});
        QCOMPARE(first["port_range"].toArray(), QJsonArray{"27000:27050"});
        QCOMPARE(first["outbound"].toString(), "game-direct");
        const auto withMeta = netch::parseGameRoutePolicy(R"({"version":1,"name":"Custom","description":"Note","fallback":"direct","rules":[{"network":"udp","ports":["443"],"action":"proxy"}]})");
        QVERIFY2(withMeta.error.isEmpty(), qPrintable(withMeta.error));
        QVERIFY(!netch::parseGameRoutePolicy(R"({"version":1,"fallback":"direct","rules":[{"domain":"test.example","action":"proxy"}]})").error.isEmpty());
        QVERIFY(!netch::parseGameRoutePolicy(R"({"version":1,"fallback":"direct","rules":[{"ports":["10-1"],"action":"proxy"}]})").error.isEmpty());
    }
    void validProfiles() {
        for (const auto& entry : netch::protocols()) {
            if (!entry.profileImplemented || !netch::contains(entry.planes, netch::Plane::Datagram)) continue;
            const auto key = QString::fromUtf8(entry.configType.data(), qsizetype(entry.configType.size()));
            QJsonObject outbound{{"type", key == "shadowsocks2022" ? "shadowsocks" : key}, {"server", "example.com"},
                {"server_port", 443}, {"password", "test"}, {"uuid", "test"}, {"method", "2022-blake3-aes-128-gcm"},
                {"tls", QJsonObject{{"enabled", true}}}};
            auto result = netch::parseProfile({{"protocol", key}, {"outbound", outbound}});
            QVERIFY2(bool(result), qPrintable(result.error));
            auto config = netch::singBoxConfig(result.profile, 17890);
            QCOMPARE(config["outbounds"].toArray().size(), 1);
            const auto in = config["inbounds"].toArray()[0].toObject();
            QCOMPARE(in["tag"].toString(), "game-in");
            QCOMPARE(in["listen"].toString(), "127.0.0.1");
            QCOMPARE(in["udp_timeout"].toString(), "15m");
            QCOMPARE(in["tcp_keep_alive"].toString(), "1m");
            QCOMPARE(in["tcp_keep_alive_interval"].toString(), "15s");
            QCOMPARE(config["route"].toObject()["final"].toString(), "proxy");
            const auto out = config["outbounds"].toArray()[0].toObject();
            QCOMPARE(out["udp_fragment"].toBool(), true);
            QCOMPARE(out["tcp_keep_alive"].toString(), "1m");
            QCOMPARE(out["tcp_keep_alive_interval"].toString(), "15s");
            if (key == "tuic") {
                QCOMPARE(out["congestion_control"].toString(), "bbr");
                QCOMPARE(out["heartbeat"].toString(), "10s");
            }
            if (key == "anytls") {
                QCOMPARE(out["min_idle_session"].toInt(), 0);
                QCOMPARE(out["idle_session_check_interval"].toString(), "30s");
                QCOMPARE(out["idle_session_timeout"].toString(), "30s");
            }
            if (key == "vless") {
                QCOMPARE(out["packet_encoding"].toString(), "xudp");
                QCOMPARE(out["tls"].toObject()["utls"].toObject()["enabled"].toBool(), true);
                QCOMPARE(out["tls"].toObject()["utls"].toObject()["fingerprint"].toString(), "chrome");
                QVERIFY(!out["tls"].toObject()["utls"].toObject().contains("disable_chrome_parrot"));
            }
            if (key == "trojan" || key == "vmess") {
                QCOMPARE(out["tls"].toObject()["utls"].toObject()["fingerprint"].toString(), "chrome");
                QVERIFY(!out["tls"].toObject()["utls"].toObject().contains("disable_chrome_parrot"));
            }
        }
        const auto grpcProfile = netch::parseProfile({
            {"protocol", "vless"},
            {"outbound", QJsonObject{{"type", "vless"}, {"server", "example.com"}, {"server_port", 443},
                {"uuid", "11111111-1111-1111-1111-111111111111"},
                {"transport", QJsonObject{{"type", "grpc"}, {"service_name", "grpc"}}}}}
        });
        QVERIFY2(bool(grpcProfile), qPrintable(grpcProfile.error));
        const auto grpcOut = netch::singBoxConfig(grpcProfile.profile, 17890)["outbounds"].toArray()[0].toObject();
        const auto grpcTransport = grpcOut["transport"].toObject();
        QCOMPARE(grpcTransport["idle_timeout"].toString(), "15s");
        QCOMPARE(grpcTransport["ping_timeout"].toString(), "15s");
        QCOMPARE(grpcTransport["permit_without_stream"].toBool(), true);
        const auto realityMeta = netch::describeProfileMetadata({
            {"protocol", "vless"},
            {"outbound", QJsonObject{{"type", "vless"}, {"flow", "xtls-rprx-vision"},
                {"packet_encoding", "xudp"}, {"tls", QJsonObject{{"enabled", true}, {"reality", QJsonObject{{"enabled", true}, {"public_key", "secret_key"}}}}}}}
        });
        QCOMPARE(realityMeta["filterGroup"].toString(), "vless");
        QCOMPARE(realityMeta["security"].toString(), "Reality");
        QCOMPARE(realityMeta["gameTier"].toInt(), 3);
        QVERIFY(realityMeta["summary"].toString().contains("Vision"));
        QVERIFY(!QJsonDocument(realityMeta).toJson().contains("secret_key"));
    }
    void rejectUnsafeOrUnsupported() {
        QVERIFY(!netch::parseProfile({{"protocol", "wireguard"}}));
        QVERIFY(!netch::parseProfile({{"protocol", "http"}}));
        QVERIFY(!netch::parseProfile({{"protocol", "bogus"}}));
        QVERIFY(!netch::parseProfile({{"protocol", "vless"}, {"outbound", QJsonObject{{"type", "vless"}, {"server", "example.com"},
            {"server_port", 443}, {"uuid", "abc"}, {"tls", QJsonObject{{"enabled", true}, {"reality", QJsonObject{{"enabled", true}}}}}}}}));
        QVERIFY(!netch::parseProfile({{"protocol", "direct"}, {"outbound", QJsonObject{{"type", "direct"}, {"detour", "proxy"}}}}));
        QVERIFY(!netch::parseProfile({{"protocol", "direct"}, {"outbound", QJsonObject{{"type", "socks"}}}}));
        QVERIFY(!netch::parseProfile({{"protocol", "socks"}, {"outbound", QJsonObject{{"type", "socks"}, {"server", "localhost"}, {"server_port", 1.5}}}}));
        QVERIFY(!netch::parseProfile({{"protocol", "direct"}, {"outbound", QJsonObject{{"type", "direct"}, {"network", "tcp"}}}}));
        QVERIFY(!netch::parseProfile({{"protocol", "direct"}, {"outbound", QJsonObject{{"type", "direct"}, {"tls", QJsonObject{{"insecure", true}}}}}}));
    }
    void generatedConfigsPassSingBoxCheck() {
        const auto core = qEnvironmentVariable("NETCH_TEST_CORE");
        if (core.isEmpty()) QSKIP("Set NETCH_TEST_CORE to sing-box executable to verify generated configs");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto checkConfig = [&](const QString& label, const QJsonObject& config) {
            const auto path = dir.filePath(label + QStringLiteral(".json"));
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QJsonDocument(config).toJson(QJsonDocument::Compact));
            f.close();
            QProcess proc;
            proc.start(core, {QStringLiteral("check"), QStringLiteral("-c"), path});
            QVERIFY2(proc.waitForFinished(10000), qPrintable(label));
            const auto output = QString::fromUtf8(proc.readAllStandardError() + proc.readAllStandardOutput());
            QVERIFY2(proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0,
                     qPrintable(QStringLiteral("%1 failed: %2").arg(label, output)));
        };
        const auto makeValidOutbound = [](const QString& key) -> QJsonObject {
            if (key == "direct") return QJsonObject{{"type", "direct"}};
            if (key == "socks") return QJsonObject{{"type", "socks"}, {"server", "example.com"}, {"server_port", 1080}};
            if (key == "shadowsocks") {
                return QJsonObject{{"type", "shadowsocks"}, {"server", "example.com"}, {"server_port", 8388},
                    {"method", "aes-128-gcm"}, {"password", "test"}};
            }
            if (key == "shadowsocks2022") {
                return QJsonObject{{"type", "shadowsocks"}, {"server", "example.com"}, {"server_port", 8388},
                    {"method", "2022-blake3-aes-128-gcm"}, {"password", "AAAAAAAAAAAAAAAAAAAAAA=="}};
            }
            if (key == "vless" || key == "vmess") {
                return QJsonObject{{"type", key}, {"server", "example.com"}, {"server_port", 443},
                    {"uuid", "11111111-1111-1111-1111-111111111111"}, {"tls", QJsonObject{{"enabled", true}}}};
            }
            if (key == "tuic") {
                return QJsonObject{{"type", "tuic"}, {"server", "example.com"}, {"server_port", 443},
                    {"uuid", "11111111-1111-1111-1111-111111111111"}, {"password", "test"},
                    {"tls", QJsonObject{{"enabled", true}}}};
            }
            if (key == "hysteria") {
                return QJsonObject{{"type", "hysteria"}, {"server", "example.com"}, {"server_port", 443},
                    {"tls", QJsonObject{{"enabled", true}}}};
            }
            return QJsonObject{{"type", key}, {"server", "example.com"}, {"server_port", 443},
                {"password", "test"}, {"tls", QJsonObject{{"enabled", true}}}};
        };
        for (const auto& entry : netch::protocols()) {
            if (!entry.profileImplemented || !netch::contains(entry.planes, netch::Plane::Datagram)) continue;
            const auto key = QString::fromUtf8(entry.configType.data(), qsizetype(entry.configType.size()));
            const auto result = netch::parseProfile({{"protocol", key}, {"outbound", makeValidOutbound(key)}});
            QVERIFY2(bool(result), qPrintable(key + ": " + result.error));
            checkConfig(key, netch::singBoxConfig(result.profile, 17890));
        }
        const auto grpcProfile = netch::parseProfile({
            {"protocol", "vless"},
            {"outbound", QJsonObject{{"type", "vless"}, {"server", "example.com"}, {"server_port", 443},
                {"uuid", "11111111-1111-1111-1111-111111111111"},
                {"transport", QJsonObject{{"type", "grpc"}, {"service_name", "grpc"}}}}}
        });
        QVERIFY2(bool(grpcProfile), qPrintable(grpcProfile.error));
        netch::GameRoutes routes;
        routes.networks = QJsonArray{QStringLiteral("203.0.113.0/24")};
        checkConfig(QStringLiteral("vless_grpc_routes"), netch::singBoxConfig(grpcProfile.profile, 17890, routes));
    }
};
QTEST_GUILESS_MAIN(RuntimeTests)
#include "RuntimeTests.moc"
