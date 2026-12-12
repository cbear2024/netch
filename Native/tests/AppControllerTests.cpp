#include "AppController.hpp"
#include <QFile>
#include <QTemporaryDir>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>

class AppControllerTests : public QObject {
    Q_OBJECT
    QTemporaryDir settingsDirectory_;
private slots:
    void initTestCase() {
        QVERIFY(settingsDirectory_.isValid()); QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDirectory_.path());
    }
    void manualGameThroughWorkerPersistsAndRemoves() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto exe = dir.filePath(QStringLiteral("测试游戏.exe"));
        QFile f(exe); QVERIFY(f.open(QIODevice::WriteOnly));
        QByteArray bytes(68, '\0'); bytes[0] = 'M'; bytes[1] = 'Z'; bytes[60] = 64; bytes.replace(64, 4, QByteArray("PE\0\0", 4)); f.write(bytes); f.close();
        AppController app(nullptr, dir.path()); QVERIFY(app.games().isEmpty());
        app.addGame(QUrl::fromLocalFile(exe), QStringLiteral("我的测试游戏"));
        QTRY_VERIFY_WITH_TIMEOUT(!app.gameScanBusy(), 5000);
        QCOMPARE(app.games().size(), 1); QCOMPARE(app.selectedGame()["name"].toString(), QStringLiteral("我的测试游戏"));
        const auto selected = app.selectedGameId();
        app.addGame(QUrl::fromLocalFile(exe), "Renamed"); QTRY_VERIFY_WITH_TIMEOUT(!app.gameScanBusy(), 5000);
        QCOMPARE(app.games().size(), 1); QCOMPARE(app.selectedGameId(), selected);
        app.addGame(QUrl::fromLocalFile(dir.filePath("missing.exe")), "Bad"); QTRY_VERIFY_WITH_TIMEOUT(!app.gameScanBusy(), 5000);
        QCOMPARE(app.games().size(), 1); QCOMPARE(app.selectedGame()["name"].toString(), "Renamed");
        {
            AppController restored(nullptr, dir.path()); QCOMPARE(restored.games().size(), 1); QCOMPARE(restored.selectedGameId(), selected);
        }
        app.removeGame(selected); QVERIFY(app.games().isEmpty()); QVERIFY(QFileInfo::exists(exe));
        AppController empty(nullptr, dir.path()); QVERIFY(empty.games().isEmpty());
    }
    void importFetchUpdatePersistRemove() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        AppController app(nullptr, dir.path());
        const auto fixture = dir.filePath("fixture.txt");
        QFile file(fixture); QVERIFY(file.open(QIODevice::WriteOnly)); file.write("socks5://node.example:1080#first"); file.close();
        app.importProfile(QUrl::fromLocalFile(fixture));
        QTRY_VERIFY_WITH_TIMEOUT(!app.subscriptionBusy(), 5000);
        QCOMPARE(app.nodes().size(), 1); QCOMPARE(app.profileName(), "first");
        QVERIFY(!app.nodes().first().toMap().contains("outbound"));
        QCOMPARE(app.nodes().first().toMap().value("filterGroup").toString(), "other");
        QCOMPARE(app.selectedNodeMeta().value("transport").toString(), "SOCKS5");
        QVERIFY(!app.selectedNodeMeta().contains("outbound"));
        QByteArray response = "socks5://node.example:1081#remote\n";
        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        connect(&server, &QTcpServer::newConnection, &server, [&] {
            auto* socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                auto buffer = socket->property("request").toByteArray() + socket->readAll(); socket->setProperty("request", buffer);
                if (!buffer.contains("\r\n\r\n")) return;
                socket->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: " + QByteArray::number(response.size()) + "\r\n\r\n" + response);
                socket->disconnectFromHost();
            });
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        });
        app.addSubscription("Airport", QString("http://127.0.0.1:%1/sub?token=secret").arg(server.serverPort()), "Test");
        QTRY_VERIFY_WITH_TIMEOUT(!app.subscriptionBusy(), 5000);
        QCOMPARE(app.subscriptions().size(), 2); QCOMPARE(app.nodes().size(), 2);
        const auto id = app.subscriptions()[1].toMap()["id"].toString();
        QVERIFY(!app.subscriptions()[1].toMap().contains("url"));
        const auto nodeId = app.nodes()[1].toMap()["id"].toString();
        app.selectNode(nodeId); QCOMPARE(app.profileName(), "remote");
        response = "<html>subscription expired token=secret</html>";
        app.updateSubscription(id); QTRY_VERIFY_WITH_TIMEOUT(!app.subscriptionBusy(), 5000);
        QCOMPARE(app.profileName(), "remote"); QCOMPARE(app.nodes().size(), 2); QVERIFY(!app.subscriptionStatus().contains("token=secret"));
        response = "socks5://node.example:1081#renamed\nsocks5://node.example:1082#new\n";
        app.updateSubscription(id); QTRY_VERIFY_WITH_TIMEOUT(!app.subscriptionBusy(), 5000);
        QCOMPARE(app.selectedNodeId(), nodeId); QCOMPARE(app.profileName(), "renamed"); QCOMPARE(app.nodes().size(), 3);
        AppController restored(nullptr, dir.path()); QCOMPARE(restored.profileName(), "renamed"); QCOMPARE(restored.nodes().size(), 3);
        app.removeSubscription(id); QCOMPARE(app.profileName(), "first"); QCOMPARE(app.nodes().size(), 1);
    }
    void legacySingleNodeMigrationDoesNotResurrectDeletedGroup() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        QFile file(dir.filePath("node.json")); QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"({"name":"legacy","protocol":"direct","outbound":{"type":"direct"}})"); file.close();
        {
            AppController app(nullptr, dir.path()); QCOMPARE(app.profileName(), "legacy"); QCOMPARE(app.nodes().size(), 1);
            app.removeSubscription(app.subscriptions().first().toMap()["id"].toString()); QVERIFY(app.nodes().isEmpty());
        }
        AppController restarted(nullptr, dir.path()); QVERIFY(restarted.nodes().isEmpty());
    }
    void corruptStoreIsPreserved() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        QFile file(dir.filePath("subscriptions.json")); QVERIFY(file.open(QIODevice::WriteOnly)); file.write("invalid"); file.close();
        AppController app(nullptr, dir.path());
        app.addSubscription("test", "http://127.0.0.1:1/sub", ""); QVERIFY(!app.subscriptionBusy());
        QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(), "invalid");
    }
    void corruptGameStoreIsPreserved() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        QFile file(dir.filePath("games.json")); QVERIFY(file.open(QIODevice::WriteOnly)); file.write("invalid"); file.close();
        AppController app(nullptr, dir.path()); app.scanGames(); QVERIFY(!app.gameScanBusy());
        QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(), "invalid");
    }
    void pasteLinksIntoManualGroup() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        AppController app(nullptr, dir.path());
        const QString vmess = "vmess://" + QString::fromLatin1(QByteArray(
            R"({"v":"2","ps":"test","add":"node.example","port":"443","id":"00000000-0000-4000-8000-000000000001","aid":"0","net":"ws","type":"none","path":"/"})").toBase64());
        const auto links = vmess + "\r\nhy2://fixture@node.example:443#HY2\r\n"
            "vless://00000000-0000-4000-8000-000000000002@node.example:443?security=tls#VLESS\r\n.invalid";
        app.importNodeLinks(links);
        QTRY_VERIFY_WITH_TIMEOUT(!app.subscriptionBusy(), 5000);
        QCOMPARE(app.nodes().size(), 3);
        QCOMPARE(app.subscriptions().size(), 1);
        QCOMPARE(app.subscriptions().first().toMap().value("name").toString(), QStringLiteral("手动节点"));
        const auto selected = app.selectedNodeId();
        QVERIFY(!selected.isEmpty());
        app.importNodeLinks(links);
        QTRY_VERIFY_WITH_TIMEOUT(!app.subscriptionBusy(), 5000);
        QCOMPARE(app.nodes().size(), 3);
        QCOMPARE(app.selectedNodeId(), selected);
        app.importNodeLinks("ss://aes-128-gcm:fixture@node.example:8388#SS");
        QTRY_VERIFY_WITH_TIMEOUT(!app.subscriptionBusy(), 5000);
        QCOMPARE(app.subscriptions().size(), 1);
        QCOMPARE(app.nodes().size(), 4);
        app.importNodeLinks("https://no-fetch.invalid/subscribe");
        QTRY_VERIFY_WITH_TIMEOUT(!app.subscriptionBusy(), 5000);
        QCOMPARE(app.nodes().size(), 4);
        AppController restored(nullptr, dir.path());
        QCOMPARE(restored.nodes().size(), 4);
        QVERIFY(restored.selectBestNode());
        QCOMPARE(restored.selectedNodeMeta().value("filterGroup").toString(), "quic");
    }
    void realLatencyBatchFlow() {
        const auto core = qEnvironmentVariable("NETCH_TEST_CORE");
        if (core.isEmpty()) QSKIP("Set NETCH_TEST_CORE to a trusted sing-box for the real latency UI flow");
        QVERIFY(QFileInfo::exists(core));
        QTemporaryDir dir; QVERIFY(dir.isValid());
        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        bool stall = false; int requests = 0;
        connect(&server, &QTcpServer::newConnection, &server, [&] {
            auto* socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                auto request = socket->property("request").toByteArray() + socket->readAll(); socket->setProperty("request", request);
                if (!request.contains("\r\n\r\n")) return;
                ++requests;
                if (!stall) socket->write("HTTP/1.1 204 No Content\r\nConnection: close\r\n\r\n");
            });
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        });
        QFile file(dir.filePath("nodes.json")); QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"([{"name":"direct","protocol":"direct","outbound":{"type":"direct"}},{"name":"dead node","protocol":"socks","outbound":{"type":"socks","server":"127.0.0.1","server_port":1,"version":"5"}}])"); file.close();
        AppController app(nullptr, dir.path()); app.setCorePath(core);
        app.importProfile(QUrl::fromLocalFile(file.fileName())); QTRY_VERIFY_WITH_TIMEOUT(!app.subscriptionBusy(), 5000);
        QCOMPARE(app.nodes().size(), 2);
        const auto selected = app.selectedNodeId();
        const auto first = app.nodes()[0].toMap()["id"].toString(), second = app.nodes()[1].toMap()["id"].toString();
        app.setLatencyTarget(QString("HTTP://127.0.0.1:%1/%70robe").arg(server.serverPort()));
        app.testNodes({first, second}); QTRY_VERIFY_WITH_TIMEOUT(!app.latencyBusy(), 15000);
        QCOMPARE(app.nodes()[0].toMap()["latency"].toMap()["category"].toString(), "success");
        QVERIFY(app.nodes()[0].toMap()["latency"].toMap().contains("latencyMs"));
        QVERIFY(!app.nodes()[1].toMap()["latency"].toMap().contains("latencyMs"));
        QCOMPARE(requests, 1); QCOMPARE(app.selectedNodeId(), selected); QVERIFY(!app.busy());
        stall = true; app.testNodes({first, second});
        QTRY_VERIFY_WITH_TIMEOUT(requests >= 2, 5000); app.cancelLatencyTests();
        QTRY_VERIFY_WITH_TIMEOUT(!app.latencyBusy(), 5000);
        QCOMPARE(app.nodes()[0].toMap()["latency"].toMap()["category"].toString(), "cancelled");
        QCOMPARE(app.nodes()[1].toMap()["latency"].toMap()["category"].toString(), "cancelled");
        app.setLatencyTarget("https://www.gstatic.com/generate_204");
        QVERIFY(!app.nodes()[0].toMap()["latency"].toMap().contains("latencyMs"));
        stall = false;
        app.setLatencyTarget(QString("HTTP://127.0.0.1:%1/%70robe").arg(server.serverPort()));
        app.selectNode(second);
        app.testAndOptimize({first, second});
        QTRY_VERIFY_WITH_TIMEOUT(!app.latencyBusy(), 15000);
        QCOMPARE(app.selectedNodeId(), first);
    }
};
QTEST_GUILESS_MAIN(AppControllerTests)
#include "AppControllerTests.moc"
