#include "HttpLatencyProbe.hpp"
#include <QFile>
#include <QJsonObject>
#include <QSignalSpy>
#include <QSslConfiguration>
#include <QSslKey>
#include <QTcpServer>
#include <QTest>

namespace {
class TlsServer : public QTcpServer {
public:
    QSslCertificate certificate;
    QSslKey key;
    void incomingConnection(qintptr descriptor) override {
        auto* socket = new QSslSocket(this);
        socket->setSocketDescriptor(descriptor); socket->setLocalCertificate(certificate); socket->setPrivateKey(key);
        socket->setPeerVerifyMode(QSslSocket::VerifyNone);
        QObject::connect(socket, &QSslSocket::readyRead, socket, [socket] {
            auto buffer = socket->property("request").toByteArray() + socket->readAll(); socket->setProperty("request", buffer);
            if (buffer.contains("\r\n\r\n")) socket->write("HTTP/1.1 204 No Content\r\nConnection: close\r\n\r\n");
        });
        socket->startServerEncryption();
    }
};
class SocksFixture : public QObject {
public:
    QTcpServer server;
    QString mode{"success"};
    QString targetHost;
    int connectCount{}, requestCount{};
    quint16 tlsPort{};
    explicit SocksFixture(QObject* parent = nullptr) : QObject(parent) {
        server.listen(QHostAddress::LocalHost, 0);
        connect(&server, &QTcpServer::newConnection, this, [this] {
            auto* socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                auto buffer = socket->property("buffer").toByteArray() + socket->readAll();
                auto stage = socket->property("stage").toInt();
                if (stage == 0 && buffer.size() >= 3) {
                    buffer.remove(0, 3); stage = 1;
                    socket->write(mode == "hello_bad" ? QByteArray::fromHex("0500") : QByteArray::fromHex("0502"));
                }
                if (stage == 1 && buffer.size() >= 2) {
                    const auto userLength = uchar(buffer[1]);
                    if (buffer.size() >= 3 + userLength) {
                        const auto full = 3 + userLength + uchar(buffer[2 + userLength]);
                        if (buffer.size() >= full) { buffer.remove(0, full); stage = 2; socket->write(mode == "auth_bad" ? QByteArray::fromHex("0101") : QByteArray::fromHex("0100")); }
                    }
                }
                if (stage == 2 && buffer.size() >= 5) {
                    const auto type = uchar(buffer[3]);
                    const auto full = type == 1 ? 10 : type == 4 ? 22 : 7 + uchar(buffer[4]);
                    if (buffer.size() >= full) {
                        ++connectCount;
                        targetHost = type == 3 ? QString::fromLatin1(buffer.mid(5, uchar(buffer[4]))) : QStringLiteral("numeric");
                        buffer.remove(0, full); stage = 3;
                        socket->write(mode == "denied" ? QByteArray::fromHex("05050001000000000000") : QByteArray::fromHex("050000017f0000011234"));
                        if (tlsPort) {
                            auto* destination = new QTcpSocket(socket);
                            socket->disconnect(socket, &QTcpSocket::readyRead, nullptr, nullptr);
                            connect(socket, &QTcpSocket::readyRead, destination, [socket, destination] { destination->write(socket->readAll()); });
                            connect(destination, &QTcpSocket::readyRead, socket, [socket, destination] { socket->write(destination->readAll()); });
                            destination->connectToHost(QHostAddress::LocalHost, tlsPort);
                        }
                    }
                }
                if (stage == 3 && buffer.contains("\r\n\r\n") && !tlsPort) {
                    stage = 4; ++requestCount;
                    QByteArray response = "HTTP/1.1 204 No Content\r\nConnection: close\r\n\r\n";
                    if (mode == "redirect") response = "HTTP/1.1 302 Found\r\nLocation: https://never-follow.invalid/\r\n\r\n";
                    if (mode == "malformed") response = "not http\r\n\r\n";
                    if (mode == "too_large") response = "HTTP/1.1 200 OK\r\nX-Large: " + QByteArray(17000, 'x') + "\r\n\r\n";
                    if (mode == "large_body") response = "HTTP/1.1 200 OK\r\nContent-Length: 65536\r\n\r\n" + QByteArray(65536, 'x');
                    if (mode == "interim") response.prepend("HTTP/1.1 100 Continue\r\n\r\n");
                    if (mode != "stall") QTimer::singleShot(mode == "delayed" ? 120 : 1, socket, [socket, response] { socket->write(response.left(1)); QTimer::singleShot(1, socket, [socket, response] { socket->write(response.mid(1)); }); });
                }
                socket->setProperty("stage", stage); socket->setProperty("buffer", buffer);
            });
        });
    }
};
}
class LatencyTests : public QObject {
    Q_OBJECT
private slots:
    void realRequestAndMeasuredDelay() {
        SocksFixture fixture; fixture.mode = "delayed";
        netch::HttpLatencyProbe probe; QSignalSpy result(&probe, &netch::HttpLatencyProbe::completed);
        probe.start(QUrl("http://unresolvable.invalid/probe?q=1"), fixture.server.serverPort(), "user", "password", 1000);
        QTRY_COMPARE_WITH_TIMEOUT(result.size(), 1, 2000);
        const auto event = result[0][0].toJsonObject();
        QVERIFY(event["ok"].toBool()); QVERIFY(event["latencyMs"].toDouble() >= 100); QCOMPARE(event["httpStatus"].toInt(), 204);
        QCOMPARE(fixture.targetHost, "unresolvable.invalid"); QCOMPARE(fixture.connectCount, 1); QCOMPARE(fixture.requestCount, 1);
    }
    void responses_data() {
        QTest::addColumn<QString>("mode"); QTest::addColumn<QString>("category");
        for (const auto& mode : {"success", "interim", "large_body"}) QTest::newRow(mode) << QString(mode) << "success";
        QTest::newRow("hello") << "hello_bad" << "proxy_error";
        QTest::newRow("auth") << "auth_bad" << "proxy_error";
        QTest::newRow("denied") << "denied" << "connection_failed";
        QTest::newRow("redirect") << "redirect" << "http_status";
        QTest::newRow("malformed") << "malformed" << "invalid_response";
        QTest::newRow("header-limit") << "too_large" << "invalid_response";
        QTest::newRow("timeout") << "stall" << "timeout";
    }
    void responses() {
        QFETCH(QString, mode); QFETCH(QString, category);
        SocksFixture fixture; fixture.mode = mode;
        netch::HttpLatencyProbe probe; QSignalSpy result(&probe, &netch::HttpLatencyProbe::completed);
        probe.start(QUrl("http://127.0.0.1:1234/probe"), fixture.server.serverPort(), "user", "password", mode == "stall" ? 200 : 1000);
        QTRY_COMPARE_WITH_TIMEOUT(result.size(), 1, 2000);
        const auto event = result[0][0].toJsonObject();
        QCOMPARE(event["category"].toString(), category);
        if (category != "success") QVERIFY(!event.contains("latencyMs"));
        if (category == "http_status") QCOMPARE(fixture.requestCount, 1);
    }
    void cancellationAndBadTarget() {
        SocksFixture fixture; fixture.mode = "stall";
        netch::HttpLatencyProbe probe; QSignalSpy result(&probe, &netch::HttpLatencyProbe::completed);
        probe.start(QUrl("http://unresolvable.invalid/"), fixture.server.serverPort(), "u", "p", 1000);
        QTRY_COMPARE_WITH_TIMEOUT(fixture.requestCount, 1, 1000); probe.cancel();
        QCOMPARE(result.size(), 1); QCOMPARE(result[0][0].toJsonObject()["category"].toString(), "cancelled");
        probe.cancel(); QCOMPARE(result.size(), 1);
        for (const auto& value : {"file:///secret", "http://user:pw@host/", "https://host/#fragment", "http://host:0/", "garbage"}) QVERIFY(!netch::validLatencyTarget(QUrl(value)));
    }
    void tlsValidation_data() {
        QTest::addColumn<bool>("trusted"); QTest::addColumn<bool>("wrongName");
        QTest::newRow("untrusted") << false << false;
        QTest::newRow("trusted") << true << false;
        QTest::newRow("hostname") << true << true;
    }
    void tlsValidation() {
        QFETCH(bool, trusted); QFETCH(bool, wrongName);
        QVERIFY(QSslSocket::supportsSsl());
        QFile cert(QStringLiteral(NETCH_TEST_FIXTURES) + "/latency-cert.pem"), key(QStringLiteral(NETCH_TEST_FIXTURES) + "/latency-key.pem");
        QVERIFY(cert.open(QIODevice::ReadOnly)); QVERIFY(key.open(QIODevice::ReadOnly));
        TlsServer server; server.certificate = QSslCertificate(cert.readAll()); server.key = QSslKey(key.readAll(), QSsl::Rsa);
        QVERIFY(!server.certificate.isNull()); QVERIFY(!server.key.isNull()); QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        const auto original = QSslConfiguration::defaultConfiguration();
        auto configuration = original; if (trusted) configuration.addCaCertificate(server.certificate);
        QSslConfiguration::setDefaultConfiguration(configuration);
        SocksFixture fixture; fixture.tlsPort = server.serverPort();
        netch::HttpLatencyProbe probe; QSignalSpy result(&probe, &netch::HttpLatencyProbe::completed);
        probe.start(QUrl(wrongName ? "https://wrong.fixture.test/" : "https://latency.fixture.test/"), fixture.server.serverPort(), "u", "p", 5000);
        QTRY_COMPARE_WITH_TIMEOUT(result.size(), 1, 6000);
        QSslConfiguration::setDefaultConfiguration(original);
        const auto event = result[0][0].toJsonObject();
        QCOMPARE(event["ok"].toBool(), trusted && !wrongName);
        if (!trusted || wrongName) { QCOMPARE(event["category"].toString(), "tls_error"); QVERIFY(!event.contains("latencyMs")); }
    }
};
QTEST_GUILESS_MAIN(LatencyTests)
#include "LatencyTests.moc"
