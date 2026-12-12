#include "Subscription.hpp"
#include "Profile.hpp"
#include "SubscriptionStore.hpp"
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>

namespace {
const QByteArray ss = "ss://YWVzLTEyOC1nY206cDp3@node.example:8388#%E9%A6%99%E6%B8%AF";
QJsonObject out(const netch::SubscriptionResult& r, int index = 0) { return r.nodes[index].toObject()["outbound"].toObject(); }
}
class SubscriptionTests : public QObject {
    Q_OBJECT
private slots:
    void base64AndMetadata() {
        const auto body = "#profile-title: base64:" + QStringLiteral("我的订阅").toUtf8().toBase64() + "\n" + ss + "\n" + ss;
        auto encoded = body.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
        encoded.insert(20, "\r\n");
        const auto r = netch::parseSubscription(encoded, {{"subscription-userinfo", "upload=12;download=34;total=56;expire=1704054600"}});
        QVERIFY2(bool(r), qPrintable(r.error)); QCOMPARE(r.nodes.size(), 1); QCOMPARE(r.skipped, 0);
        QCOMPARE(r.nodes[0].toObject()["name"].toString(), QStringLiteral("香港"));
        QCOMPARE(out(r)["password"].toString(), "p:w"); QCOMPARE(r.metadata["title"].toString(), QStringLiteral("我的订阅"));
        QCOMPARE(r.metadata["usage"].toObject()["total"].toInt(), 56);
        const auto response = netch::parseSubscription(body, {{"Profile-Title", "Response"}});
        QCOMPARE(response.metadata["title"].toString(), "Response");
        const auto disposition = netch::parseSubscription(ss, {{"content-disposition", "attachment; filename*=UTF-8''%E4%B8%AD%E6%96%87"}});
        QCOMPARE(disposition.metadata["title"].toString(), QStringLiteral("中文"));
        QVERIFY(!netch::parseSubscription(ss, {{"subscription-userinfo", "download=2;total=4"}}).metadata.contains("usage"));
        QVERIFY(!netch::parseSubscription(QByteArray::fromHex("fffe")).error.isEmpty());
        QVERIFY(!netch::parseSubscription(QByteArray("//4=")).error.isEmpty());
    }
    void links_data() {
        QTest::addColumn<QByteArray>("link"); QTest::addColumn<QString>("protocol");
        QTest::newRow("legacy-ss") << ("ss://" + QByteArray("aes-128-gcm:pw@[::1]:8388").toBase64() + "#ipv6") << "shadowsocks";
        QTest::newRow("ss2022") << QByteArray("ss://2022-blake3-aes-128-gcm:YWJjZA%3D%3D@node.example:443#2022") << "shadowsocks2022";
        QTest::newRow("socks") << QByteArray("socks5://u:p%40ss@[::1]:1080#socks") << "socks";
        QTest::newRow("vless") << QByteArray("vless://abc@node.example:443?encryption=none&security=reality&pbk=key&sid=0001&fp=chrome&sni=cdn.example&type=ws&path=%2Fgame&host=ws.example#reality") << "vless";
        QTest::newRow("trojan") << QByteArray("trojan://p%40ss%3Aword@node.example:443?sni=cdn.example&type=grpc&serviceName=game#trojan") << "trojan";
        QTest::newRow("anytls") << QByteArray("anytls://pw@node.example:443?sni=cdn.example#anytls") << "anytls";
        QTest::newRow("hy1") << QByteArray("hysteria://node.example:443?auth=secret&upmbps=20&downmbps=100#hy1") << "hysteria";
        QTest::newRow("hy2") << QByteArray("hy2://secret@node.example:443?sni=cdn.example&obfs=salamander&obfs-password=abc#hy2") << "hysteria2";
        QTest::newRow("tuic") << QByteArray("tuic://abc:pw@node.example:443?congestion_control=bbr&udp_relay_mode=native#tuic") << "tuic";
        QTest::newRow("vmess") << ("vmess://" + QByteArray(R"({"v":"2","ps":"vm","add":"node.example","port":"443","id":"abc","aid":"0","net":"ws","type":"none","host":"cdn.example","path":"/game","tls":"tls","sni":"cdn.example"})").toBase64()) << "vmess";
    }
    void links() {
        QFETCH(QByteArray, link); QFETCH(QString, protocol);
        const auto r = netch::parseSubscription(link);
        QVERIFY2(bool(r), qPrintable(r.error)); QCOMPARE(r.nodes.size(), 1); QCOMPARE(r.nodes[0].toObject()["protocol"].toString(), protocol);
        if (protocol == "trojan") QCOMPARE(out(r)["password"].toString(), "p@ss:word");
        if (protocol == "socks") QCOMPARE(out(r)["password"].toString(), "p@ss");
        if (protocol == "vless") {
            QCOMPARE(out(r)["tls"].toObject()["reality"].toObject()["short_id"].toString(), "0001");
            QCOMPARE(out(r)["transport"].toObject()["path"].toString(), "/game");
        }
    }
    void yamlAndIsolation() {
        const auto r = netch::parseSubscription(R"(
mixed-port: 9999
rules: [MATCH,DIRECT]
proxy-providers: {external: {url: 'https://never-fetch.example'}}
proxies:
  - {name: YAML-SS, type: ss, server: node.example, port: 8388, cipher: aes-128-gcm, password: 001234, udp: true, tfo: false, mptcp: false}
  - name: YAML-Reality
    type: vless
    server: node.example
    port: 443
    uuid: abc
    tls: true
    servername: cdn.example
    client-fingerprint: chrome
    reality-opts: {public-key: key, short-id: 0001}
    network: ws
    ws-opts: {path: /game, headers: {Host: cdn.example}, max-early-data: 1024, early-data-header-name: Sec-WebSocket-Protocol}
  - {name: legacy, type: ssr, server: node.example, port: 443}
)");
        QVERIFY2(bool(r), qPrintable(r.error)); QCOMPARE(r.nodes.size(), 2); QCOMPARE(r.skipped, 1);
        QCOMPARE(out(r)["password"].toString(), "001234");
        QVERIFY(!out(r).contains("transport"));
        QCOMPARE(out(r, 1)["tls"].toObject()["reality"].toObject()["short_id"].toString(), "0001");
        QCOMPARE(out(r, 1)["transport"].toObject()["max_early_data"].toInt(), 1024);
        QVERIFY(!out(r).contains("rules")); QVERIFY(!out(r).contains("mixed-port"));
        const auto json = netch::parseSubscription(R"({"inbounds":[{"listen":"0.0.0.0"}],"outbounds":[{"type":"selector","tag":"pick","outbounds":["ss"]},{"type":"shadowsocks","tag":"ss","server":"node.example","server_port":8388,"method":"aes-128-gcm","password":"pw"}]})");
        QCOMPARE(json.nodes.size(), 1); QCOMPARE(json.skipped, 1); QCOMPARE(out(json)["tag"].toString(), "proxy");
    }
    void hysteria2PortHoppingAndCatalog() {
        const auto links = netch::parseSubscription("hy2://test@[2001:db8::1]:443,2000-3000/?sni=test.example#IPv6\n"
            "hysteria2://test@test.example?mport=443,4000-4050&hopInterval=15s#Ranges\n"
            "hy2://test@test.example?insecure=1#Certificate");
        QVERIFY2(bool(links), qPrintable(links.error));
        QCOMPARE(links.nodes.size(), 3);
        QCOMPARE(out(links)["server"].toString(), "2001:db8::1");
        QCOMPARE(out(links)["server_ports"].toArray(), (QJsonArray{"443:443", "2000:3000"}));
        QVERIFY(!out(links).contains("server_port"));
        QCOMPARE(out(links, 1)["hop_interval"].toString(), "15s");
        QVERIFY(netch::parseProfile(links.nodes[0].toObject()));
        QVERIFY(netch::parseProfile(links.nodes[2].toObject()));
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        netch::SubscriptionStore store(dir.filePath("hy2.json"));
        QVERIFY(store.add("hy2", "", "", links).isEmpty());
        QVERIFY(store.load().isEmpty());
        QCOMPARE(store.groups()[0].toObject()["nodes"].toArray().size(), 3);
        const auto yaml = netch::parseSubscription("proxies:\n  - {name: H2, type: hysteria2, server: test.example, ports: '443,2000-3000', password: test, hop-interval: 15, skip-cert-verify: true}\n");
        QVERIFY2(bool(yaml), qPrintable(yaml.error));
        QCOMPARE(out(yaml)["hop_interval"].toString(), "15s");
        QVERIFY(netch::parseProfile(yaml.nodes[0].toObject()));
        const auto pinned = netch::parseSubscription("hy2://pw@test.example?pinSHA256=abc");
        QVERIFY(pinned); QVERIFY(!netch::parseProfile(pinned.nodes[0].toObject()));
        QVERIFY(!netch::parseSubscription("hy2://pw@test.example?mport=4000-20"));
    }
    void protocolEnhancements() {
        const auto r = netch::parseSubscription(
            "vless://id1@node.example:443?security=reality&pbk=pubk&sid=01&flow=xtls-rprx-vision&type=raw#RawVision\n"
            "vless://id2@node.example:443?security=tls&type=ws&path=%2Fchat%3Fed%3D2048&host=cdn.example#WsEarly\n"
            "ss://YWVzLTEyOC1nY206cHc@node.example:8388?uot=1#SsUot\n"
            "hy2://pw@node.example:443?hopInterval=25&upmbps=50&downmbps=200&obfs=none#Hy2Opt\n"
            "tuic://id3:pw@node.example:443?congestion-control=bbr&udp-relay-mode=native&reduce-rtt=1#TuicOpt\n");
        QVERIFY2(bool(r), qPrintable(r.error));
        QCOMPARE(r.nodes.size(), 5);
        QCOMPARE(out(r, 0)["flow"].toString(), "xtls-rprx-vision");
        QVERIFY(!out(r, 0).contains("transport"));
        QCOMPARE(out(r, 1)["transport"].toObject()["path"].toString(), "/chat");
        QCOMPARE(out(r, 1)["transport"].toObject()["max_early_data"].toInt(), 2048);
        QCOMPARE(out(r, 2)["udp_over_tcp"].toBool(), true);
        QCOMPARE(out(r, 3)["hop_interval"].toString(), "25s");
        QCOMPARE(out(r, 3)["up_mbps"].toInt(), 50);
        QCOMPARE(out(r, 3)["down_mbps"].toInt(), 200);
        QVERIFY(!out(r, 3).contains("obfs"));
        QCOMPARE(out(r, 4)["congestion_control"].toString(), "bbr");
        QCOMPARE(out(r, 4)["udp_relay_mode"].toString(), "native");
        QCOMPARE(out(r, 4)["zero_rtt_handshake"].toBool(), true);
        const auto clashYaml = netch::parseSubscription(
            "proxies:\n"
            "  - {name: H2Clash, type: hysteria2, server: node.example, port: 443, password: pw, up: '80 Mbps', down: '300', hop-interval: 12, obfs: none, alpn: h3}\n"
            "  - {name: SsClash, type: ss, server: node.example, port: 8388, cipher: aes-128-gcm, password: pw, udp: true, udp-over-tcp: true}\n");
        QVERIFY2(bool(clashYaml), qPrintable(clashYaml.error));
        QCOMPARE(clashYaml.nodes.size(), 2);
        QCOMPARE(out(clashYaml, 0)["up_mbps"].toInt(), 80);
        QCOMPARE(out(clashYaml, 0)["down_mbps"].toInt(), 300);
        QCOMPARE(out(clashYaml, 0)["hop_interval"].toString(), "12s");
        QVERIFY(!out(clashYaml, 0).contains("obfs"));
        QCOMPARE(out(clashYaml, 0)["tls"].toObject()["alpn"].toArray(), (QJsonArray{"h3"}));
        QCOMPARE(out(clashYaml, 1)["udp_over_tcp"].toBool(), true);

        const auto realTuic = netch::parseSubscription(
            "tuic://d6f6b24f-b717-4748-9841-167413c734e2%3Ad6f6b24f-b717-4748-9841-167413c734e2@1.12.68.160:34058"
            "?sni=hcix.6807251.xyz&alpn=h3&insecure=1&allowInsecure=1&congestion_control=bbr#HK%2004");
        QVERIFY2(bool(realTuic), qPrintable(realTuic.error));
        QCOMPARE(realTuic.nodes.size(), 1);
        const auto tuicNode = realTuic.nodes[0].toObject();
        QCOMPARE(tuicNode["name"].toString(), QStringLiteral("HK 04"));
        QCOMPARE(out(realTuic)["uuid"].toString(), QStringLiteral("d6f6b24f-b717-4748-9841-167413c734e2"));
        QCOMPARE(out(realTuic)["password"].toString(), QStringLiteral("d6f6b24f-b717-4748-9841-167413c734e2"));
        QCOMPARE(out(realTuic)["server"].toString(), QStringLiteral("1.12.68.160"));
        QCOMPARE(out(realTuic)["server_port"].toInt(), 34058);
        QCOMPARE(out(realTuic)["congestion_control"].toString(), QStringLiteral("bbr"));
        QCOMPARE(out(realTuic)["tls"].toObject()["server_name"].toString(), QStringLiteral("hcix.6807251.xyz"));
        QCOMPARE(out(realTuic)["tls"].toObject()["insecure"].toBool(), true);
        QCOMPARE(out(realTuic)["tls"].toObject()["alpn"].toArray(), (QJsonArray{"h3"}));
        QVERIFY2(bool(netch::parseProfile(tuicNode)), qPrintable(netch::parseProfile(tuicNode).error));

        const auto insecureTrojan = netch::parseSubscription("trojan://pw@node.example:443?allowInsecure=1#Tr");
        QVERIFY2(bool(insecureTrojan), qPrintable(insecureTrojan.error));
        QVERIFY(bool(netch::parseProfile(insecureTrojan.nodes[0].toObject())));
    }
    void tolerantRealWorldLinksAndEdgeCases() {
        // Unencoded spaces, CJK, pipes, brackets, and stray '%' in fragments
        const auto tolerantLinks = netch::parseSubscription(
            "tuic://id:pw@1.2.3.4:443?sni=a.com#香港 | 专线 01\n"
            "vless://id@1.2.3.4:443?security=tls&sni=a.com#HK [IEPL] 100%\n");
        QVERIFY2(bool(tolerantLinks), qPrintable(tolerantLinks.error));
        QCOMPARE(tolerantLinks.nodes.size(), 2);
        QCOMPARE(tolerantLinks.nodes[0].toObject()["name"].toString(), QStringLiteral("香港 | 专线 01"));
        QCOMPARE(out(tolerantLinks, 0)["server"].toString(), QStringLiteral("1.2.3.4"));
        QCOMPARE(out(tolerantLinks, 0)["tls"].toObject()["server_name"].toString(), QStringLiteral("a.com"));
        QVERIFY(bool(netch::parseProfile(tolerantLinks.nodes[0].toObject())));
        QCOMPARE(tolerantLinks.nodes[1].toObject()["name"].toString(), QStringLiteral("HK [IEPL] 100%"));
        QVERIFY(bool(netch::parseProfile(tolerantLinks.nodes[1].toObject())));

        // ss://BASE64?query#fragment, URL-safe unpadded base64 with /?query, and %3A userinfo
        const QByteArray ssPayload = QByteArray("aes-128-gcm:p:w@node.example:8388").toBase64();
        const QByteArray ssPayloadUnpadded = QByteArray("aes-256-gcm:secret@node2.example:8389")
            .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
        const auto ssLinks = netch::parseSubscription(
            "ss://" + ssPayload + "?uot=1#SSNode\n"
            "ss://" + ssPayloadUnpadded + "/?udp-over-tcp=true#SSNode2\n"
            "ss://2022-blake3-aes-256-gcm%3AYWJjZA%3D%3D@node3.example:443#SS2022\n"
            "socks://user%3Apass@node4.example:1080#SocksEncoded\n");
        QVERIFY2(bool(ssLinks), qPrintable(ssLinks.error));
        QCOMPARE(ssLinks.nodes.size(), 4);
        QCOMPARE(ssLinks.nodes[0].toObject()["name"].toString(), QStringLiteral("SSNode"));
        QCOMPARE(out(ssLinks, 0)["method"].toString(), QStringLiteral("aes-128-gcm"));
        QCOMPARE(out(ssLinks, 0)["password"].toString(), QStringLiteral("p:w"));
        QCOMPARE(out(ssLinks, 0)["udp_over_tcp"].toBool(), true);
        QCOMPARE(out(ssLinks, 1)["method"].toString(), QStringLiteral("aes-256-gcm"));
        QCOMPARE(out(ssLinks, 1)["password"].toString(), QStringLiteral("secret"));
        QCOMPARE(out(ssLinks, 1)["server_port"].toInt(), 8389);
        QCOMPARE(out(ssLinks, 1)["udp_over_tcp"].toBool(), true);
        QCOMPARE(ssLinks.nodes[2].toObject()["protocol"].toString(), QStringLiteral("shadowsocks2022"));
        QCOMPARE(out(ssLinks, 2)["password"].toString(), QStringLiteral("YWJjZA=="));
        QCOMPARE(out(ssLinks, 3)["username"].toString(), QStringLiteral("user"));
        QCOMPARE(out(ssLinks, 3)["password"].toString(), QStringLiteral("pass"));

        // UTF-8 BOM + CRLF + zero-width space pasted multiline links
        const QByteArray bomMultiline =
            QByteArray("\xEF\xBB\xBF") +
            QByteArray::fromStdString("\u200B") +
            "tuic://id1:pw1@1.2.3.4:443?sni=a.com#BOM1\r\n" +
            QByteArray::fromStdString("\u200B") +
            "ss://" + ssPayload + "?uot=1#BOM2\r\n";
        const auto bomParsed = netch::parseSubscription(bomMultiline);
        QVERIFY2(bool(bomParsed), qPrintable(bomParsed.error));
        QCOMPARE(bomParsed.nodes.size(), 2);
        QCOMPARE(bomParsed.nodes[0].toObject()["name"].toString(), QStringLiteral("BOM1"));
        QCOMPARE(bomParsed.nodes[1].toObject()["name"].toString(), QStringLiteral("BOM2"));
        const auto bomBase64Parsed = netch::parseSubscription(bomMultiline.toBase64());
        QVERIFY2(bool(bomBase64Parsed), qPrintable(bomBase64Parsed.error));
        QCOMPARE(bomBase64Parsed.nodes.size(), 2);

        // VMess edge cases: alpn array, numeric port, net=tcp+type=none, tls="1"/true/"none"
        const QByteArray vm1 = R"({"v":"2","ps":"vm-arr","add":"node.example","port":443,"id":"abc","aid":0,"net":"tcp","type":"none","tls":"1","alpn":["h2","http/1.1"]})";
        const QByteArray vm2 = R"({"v":"2","ps":"vm-bool","add":"node.example","port":"8443","id":"abc","aid":"0","net":"ws","type":"","host":"ws.example","path":"/ws","tls":true,"alpn":"h2,http/1.1"})";
        const QByteArray vm3 = R"({"v":"2","ps":"vm-plain","add":"node.example","port":80,"id":"abc","net":"tcp","type":"none","tls":"none"})";
        const auto vmessRes = netch::parseSubscription(
            "vmess://" + vm1.toBase64() + "\r\n" +
            "vmess://" + vm2.toBase64() + "\r\n" +
            "vmess://" + vm3.toBase64() + "\r\n");
        QVERIFY2(bool(vmessRes), qPrintable(vmessRes.error));
        QCOMPARE(vmessRes.nodes.size(), 3);
        QCOMPARE(out(vmessRes, 0)["server_port"].toInt(), 443);
        QVERIFY(!out(vmessRes, 0).contains("transport"));
        QCOMPARE(out(vmessRes, 0)["tls"].toObject()["alpn"].toArray(), (QJsonArray{"h2", "http/1.1"}));
        QCOMPARE(out(vmessRes, 1)["tls"].toObject()["server_name"].toString(), QStringLiteral("ws.example"));
        QCOMPARE(out(vmessRes, 1)["tls"].toObject()["alpn"].toArray(), (QJsonArray{"h2", "http/1.1"}));
        QVERIFY(!out(vmessRes, 2).contains("tls"));
    }
    void rejectsInvalidAndUnsupported() {
        for (const QByteArray& body : QList<QByteArray>{
            "<html>expired</html>", "", "{no-json}", "proxies: [broken", "proxies: [{type: ss, type: trojan}]",
            "proxies: [{name: recurse, nested: &x [*x]}]", "proxy-providers: {only: {url: https://never-fetch.example}}",
            "vless://id@node.example:443?type=xhttp", "ss://YWVzLTEyOC1nY206cHc@node.example:8388?plugin=v2ray-plugin",
            "tuic://node.example:443", "socks5://node.example:70000",
            "proxies: [{name: n, type: ss, server: node.example, port: 8, cipher: aes-128-gcm, password: pw, udp: false}]",
            "{\"outbounds\":[{\"type\":\"direct\",\"detour\":\"evil\"}]}"}) {
            const auto r = netch::parseSubscription(body); QVERIFY2(!r, body.constData()); QVERIFY(!r.error.isEmpty());
        }
        QVERIFY(netch::parseSubscription("vless://id@node.example:443?type=xhttp").error.contains(QStringLiteral("xhttp")));
        QVERIFY(netch::parseSubscription("ss://YWVzLTEyOC1nY206cHc@node.example:8388?plugin=v2ray-plugin").error.contains(QStringLiteral("SIP003")));
        QVERIFY(netch::parseSubscription("tuic://node.example:443").error.contains(QStringLiteral("uuid")));
        QVERIFY(netch::parseSubscription("ssr://abc").error.contains(QStringLiteral("ssr")));
        QVERIFY(!netch::parseSubscription(QByteArray(netch::subscriptionBodyLimit + 1, 'x')));
        auto many = ss + '\n';
        for (int i = 0; i < 520; ++i) many += QByteArray("socks5://node.example:") + QByteArray::number(i + 1) + '\n';
        const auto bounded = netch::parseSubscription(many); QCOMPARE(bounded.nodes.size(), netch::subscriptionNodeLimit); QVERIFY(bounded.skipped > 0);
    }
    void storeAtomicUpdateAndSelection() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto path = dir.filePath("subscriptions.json");
        netch::SubscriptionStore store(path); QVERIFY(store.load().isEmpty());
        const auto initial = netch::parseSubscription(ss + "\nsocks5://node.example:1080#second");
        QVERIFY(store.add("Airport", "https://sub.example/api?token=secret", "UA", initial).isEmpty());
        const auto group = store.groups()[0].toObject()["id"].toString();
        const auto id = group + "/" + initial.nodes[1].toObject()["id"].toString();
        QVERIFY(store.select(id).isEmpty());
        const auto reordered = netch::parseSubscription("socks5://node.example:1080#renamed\n" + ss);
        QVERIFY(store.replace(group, reordered).isEmpty()); QCOMPARE(store.selected(), id); QCOMPARE(store.selectedProfile()["name"].toString(), "renamed");
        QVERIFY(!store.replace(group, netch::parseSubscription("expired")).isEmpty()); QCOMPARE(store.selected(), id); QCOMPARE(store.groups()[0].toObject()["nodes"].toArray().size(), 2);
        netch::SubscriptionStore reloaded(path); QVERIFY(reloaded.load().isEmpty()); QCOMPARE(reloaded.selected(), id);
        QVERIFY(!reloaded.add("duplicate", "https://sub.example/api?token=secret", "", initial).isEmpty());
        QVERIFY(reloaded.replace(group, netch::parseSubscription(ss)).isEmpty()); QVERIFY(reloaded.selected() != id);
        QVERIFY(reloaded.remove(group).isEmpty()); QVERIFY(reloaded.selected().isEmpty()); QVERIFY(reloaded.selectedProfile().isEmpty());
        netch::SubscriptionStore empty(path); QVERIFY(empty.load().isEmpty()); QVERIFY(empty.groups().isEmpty());
        netch::SubscriptionStore unwritable(dir.path());
        QVERIFY(!unwritable.add("will fail", "", "", initial).isEmpty()); QVERIFY(unwritable.groups().isEmpty());
        QFile corrupt(path); QVERIFY(corrupt.open(QIODevice::WriteOnly)); corrupt.write("invalid"); corrupt.close();
        netch::SubscriptionStore broken(path); QVERIFY(!broken.load().isEmpty());
    }
    void urlValidation() {
        QVERIFY(netch::validSubscriptionUrl("https://sub.example/api?token=abc"));
        QVERIFY(netch::validSubscriptionUrl("http://127.0.0.1:9999/sub"));
        for (const auto& value : {"file:///secret", "ftp://example.com/a", "https://u:p@example.com", "https://example.com/#url", "nonsense"}) QVERIFY(!netch::validSubscriptionUrl(value));
    }
};
QTEST_GUILESS_MAIN(SubscriptionTests)
#include "SubscriptionTests.moc"
