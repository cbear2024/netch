#include "Profile.hpp"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSet>
#include <QRegularExpression>

namespace netch {
QJsonArray normalizeHysteriaPorts(const QString& ranges) {
    static const QRegularExpression syntax(R"(^([0-9]{1,5})(?:[:-]([0-9]{1,5}))?$)");
    QJsonArray result;
    if (ranges.size() > 4096) return {};
    for (const auto& range : ranges.split(',')) {
        const auto match = syntax.match(range.trimmed());
        if (!match.hasMatch()) return {};
        const auto first = match.captured(1).toInt();
        const auto last = match.captured(2).isEmpty() ? first : match.captured(2).toInt();
        if (first < 1 || last < first || last > 65535 || result.size() >= 128) return {};
        result.append(QStringLiteral("%1:%2").arg(first).arg(last));
    }
    return result;
}
ProfileResult readProfile(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {{}, QStringLiteral("无法读取节点文件")};
    if (file.size() > 64 * 1024) return {{}, QStringLiteral("节点文件超过 64 KiB")};
    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !document.isObject())
        return {{}, QStringLiteral("节点文件必须是有效的 JSON 对象")};
    return parseProfile(document.object());
}
ProfileResult parseProfile(const QJsonObject& object, ProfileUse use) {
    const auto key = object.value("protocol").toString().toStdString();
    const auto* descriptor = findProtocol(key);
    if (!descriptor) return {{}, QStringLiteral("未知协议")};
    const auto selected = selectProtocol(descriptor->id, Plane::Stream | Plane::Datagram);
    if (!selected) return {{}, QString::fromStdString(selected.error)};
    Profile profile{object.value("name").toString(), descriptor->id, object.value("outbound").toObject()};
    if (profile.name.trimmed().isEmpty()) profile.name = QString::fromUtf8(descriptor->name.data(), qsizetype(descriptor->name.size()));
    auto& out = profile.outbound;
    const auto expectedType = descriptor->id == Protocol::Shadowsocks2022 ? "shadowsocks" : descriptor->configType;
    if (out.value("type").toString().toStdString() != expectedType)
        return {{}, QStringLiteral("protocol 与 outbound.type 不匹配")};
    // The application owns routing and listening; a single-node file cannot
    // smuggle a detour graph, external executable or additional listeners.
    if (out.contains("detour") || out.contains("routing_mark") || out.contains("bind_interface"))
        return {{}, QStringLiteral("节点文件不能覆盖路由或出口接口")};
    if (out.value("network").toString() == "tcp")
        return {{}, QStringLiteral("游戏节点必须允许 UDP")};
    if (descriptor->id != Protocol::Direct) {
        const auto host = out.value("server").toString();
        const auto portValue = out.value("server_port");
        const auto port = portValue.toDouble(-1);
        bool validPort = port >= 1 && port <= 65535 && port == int(port);
        if (descriptor->id == Protocol::Hysteria2 && out.contains("server_ports")) {
            QStringList ranges;
            for (const auto& range : out.value("server_ports").toArray()) ranges.append(range.toString());
            const auto normalized = normalizeHysteriaPorts(ranges.join(','));
            validPort = !normalized.isEmpty() && normalized.size() == ranges.size();
            if (validPort) {
                out["server_ports"] = normalized;
                out.remove("server_port");
            }
        }
        if (host.trimmed().isEmpty() || host.size() > 253 || !validPort)
            return {{}, QStringLiteral("节点地址或端口无效")};
    }
    const auto requireString = [&](const char* key) { return !out.value(QLatin1String(key)).toString().isEmpty(); };
    if ((descriptor->id == Protocol::Tuic5 || descriptor->id == Protocol::Vless || descriptor->id == Protocol::Vmess) && !requireString("uuid"))
        return {{}, QStringLiteral("该协议需要 uuid")};
    if ((descriptor->id == Protocol::Tuic5 || descriptor->id == Protocol::Trojan || descriptor->id == Protocol::AnyTls ||
         descriptor->id == Protocol::Hysteria2 || descriptor->id == Protocol::Shadowsocks || descriptor->id == Protocol::Shadowsocks2022) && !requireString("password"))
        return {{}, QStringLiteral("该协议需要 password")};
    if (descriptor->id == Protocol::Shadowsocks || descriptor->id == Protocol::Shadowsocks2022) {
        if (!requireString("method")) return {{}, QStringLiteral("Shadowsocks 需要 method")};
        if (descriptor->id == Protocol::Shadowsocks2022 && !out.value("method").toString().startsWith("2022-"))
            return {{}, QStringLiteral("Shadowsocks 2022 必须使用 2022 加密方法")};
    }
    if (descriptor->id == Protocol::Socks5 && out.value("version").toString("5") != "5")
        return {{}, QStringLiteral("UDP Associate 需要 SOCKS5")};
    if (descriptor->id == Protocol::Tuic5 || descriptor->id == Protocol::Hysteria1 || descriptor->id == Protocol::Hysteria2 ||
        descriptor->id == Protocol::Trojan || descriptor->id == Protocol::AnyTls) {
        if (!out.value("tls").toObject().value("enabled").toBool())
            return {{}, QStringLiteral("该协议需要启用 TLS")};
    }
    const auto tlsObj = out.value("tls").toObject();
    if (tlsObj.value("reality").toObject().value("enabled").toBool() &&
        tlsObj.value("reality").toObject().value("public_key").toString().trimmed().isEmpty())
        return {{}, QStringLiteral("Reality 节点缺少公钥（public_key）")};
    if (tlsObj.value("insecure").toBool() &&
        (descriptor->id == Protocol::Direct || descriptor->id == Protocol::Socks5))
        return {{}, QStringLiteral("该协议不支持 TLS insecure 配置")};
    if (out.contains("netch_certificate_pin") && !(use == ProfileUse::Catalog && descriptor->id == Protocol::Hysteria2))
        return {{}, QStringLiteral("此 Hysteria 2 链接要求固定证书指纹，当前核心转换不支持此指纹类型")};
    out.insert("tag", "proxy");
    return {profile, {}};
}
namespace {
bool supportsDialerKeepAlive(Protocol protocol) {
    switch (protocol) {
    case Protocol::Vless:
    case Protocol::Vmess:
    case Protocol::Trojan:
    case Protocol::AnyTls:
    case Protocol::Shadowsocks:
    case Protocol::Shadowsocks2022:
    case Protocol::Socks5:
    case Protocol::Direct:
    case Protocol::Tuic5:
    case Protocol::Hysteria1:
    case Protocol::Hysteria2:
        return true;
    default:
        return false;
    }
}
void optimizeOutbound(Protocol protocol, QJsonObject& out) {
    if (!out.contains("udp_fragment")) out.insert("udp_fragment", true);
    if (supportsDialerKeepAlive(protocol)) {
        if (!out.contains("tcp_keep_alive")) out.insert("tcp_keep_alive", QStringLiteral("1m"));
        if (!out.contains("tcp_keep_alive_interval")) out.insert("tcp_keep_alive_interval", QStringLiteral("15s"));
    }
    if (protocol == Protocol::Vless || protocol == Protocol::Vmess || protocol == Protocol::Trojan || protocol == Protocol::AnyTls) {
        auto tls = out.value("tls").toObject();
        if (tls.value("enabled").toBool() && !tls.contains("utls")) {
            tls.insert("utls", QJsonObject{{"enabled", true}, {"fingerprint", QStringLiteral("chrome")}});
            out.insert("tls", tls);
        }
    }
    if (out.contains("transport") && out.value("transport").isObject()) {
        auto transport = out.value("transport").toObject();
        if (transport.value("type").toString() == QLatin1String("grpc")) {
            if (!transport.contains("idle_timeout")) transport.insert("idle_timeout", QStringLiteral("15s"));
            if (!transport.contains("ping_timeout")) transport.insert("ping_timeout", QStringLiteral("15s"));
            if (!transport.contains("permit_without_stream")) transport.insert("permit_without_stream", true);
            out.insert("transport", transport);
        }
    }
    if (protocol == Protocol::Tuic5) {
        if (out.value("congestion_control").toString().isEmpty()) out.insert("congestion_control", QStringLiteral("bbr"));
        if (out.value("heartbeat").toString().isEmpty()) out.insert("heartbeat", QStringLiteral("10s"));
    } else if (protocol == Protocol::AnyTls) {
        if (!out.contains("idle_session_check_interval")) out.insert("idle_session_check_interval", QStringLiteral("30s"));
        if (!out.contains("idle_session_timeout")) out.insert("idle_session_timeout", QStringLiteral("30s"));
        if (!out.contains("min_idle_session")) out.insert("min_idle_session", 0);
    } else if (protocol == Protocol::Vless) {
        if (out.value("packet_encoding").toString().isEmpty()) out.insert("packet_encoding", QStringLiteral("xudp"));
    } else if (protocol == Protocol::Hysteria1) {
        if (out.value("up_mbps").toInt() <= 0) out.insert("up_mbps", 10);
        if (out.value("down_mbps").toInt() <= 0) out.insert("down_mbps", 100);
    } else if (protocol == Protocol::Hysteria2) {
        const auto hop = out.value("hop_interval").toString().trimmed();
        static const QRegularExpression digitsOnly(QStringLiteral("^[0-9]+$"));
        if (digitsOnly.match(hop).hasMatch()) out.insert("hop_interval", hop + QStringLiteral("s"));
    }
}
QString protocolOptimizationHint(Protocol id) {
    switch (id) {
    case Protocol::Hysteria2: return QStringLiteral("QUIC · 端口跳跃 / Brutal 拥塞控制 / Salamander 混淆");
    case Protocol::Tuic5: return QStringLiteral("QUIC · 默认 BBR + 10s 心跳 / 原生 UDP 多路复用");
    case Protocol::Vless: return QStringLiteral("TCP · Vision 穿透 / Reality + uTLS 指纹 / XUDP 锥形 NAT");
    case Protocol::Shadowsocks2022: return QStringLiteral("AEAD-2022 抗重放 · 支持 UoT 与 UDP 分片优化");
    case Protocol::Trojan: return QStringLiteral("TLS 伪装 · 自动启用 uTLS Chrome 指纹 / UDP 分片优化");
    case Protocol::AnyTls: return QStringLiteral("TLS 会话复用 · 空闲会话超时回收 + uTLS 抗识别");
    case Protocol::Shadowsocks: return QStringLiteral("AEAD 轻量转发 · 支持 UoT / UDP 分片优化");
    case Protocol::Vmess: return QStringLiteral("AEAD · WS 0-RTT + uTLS 伪装 / 多传输承载");
    case Protocol::Hysteria1: return QStringLiteral("QUIC v1 · 自动补全带宽限制与 UDP 分片");
    case Protocol::Socks5: return QStringLiteral("标准 SOCKS5 UDP Associate / UoT");
    case Protocol::Direct: return QStringLiteral("本地直连出站 · 自动分流规则兜底");
    case Protocol::Http:
    case Protocol::Naive: return QStringLiteral("仅提供 TCP 流转发，不承载游戏 UDP");
    case Protocol::WireGuard:
    case Protocol::OpenVpn:
    case Protocol::Masque: return QStringLiteral("IP Tunnel 数据平面，待独立驱动适配器");
    default: return QStringLiteral("独立适配器协议，当前版本暂未启用");
    }
}
QString protocolTransportTag(Protocol id) {
    switch (id) {
    case Protocol::Hysteria1:
    case Protocol::Hysteria2:
    case Protocol::Tuic5: return QStringLiteral("QUIC / UDP");
    case Protocol::Direct: return QStringLiteral("Direct");
    case Protocol::Socks5: return QStringLiteral("SOCKS5");
    case Protocol::WireGuard:
    case Protocol::OpenVpn:
    case Protocol::Masque: return QStringLiteral("IP Tunnel");
    case Protocol::Http:
    case Protocol::Naive: return QStringLiteral("TCP Only");
    default: return QStringLiteral("TCP / TLS");
    }
}
struct RegionInfo {
    QString code;
    QString label;
};
RegionInfo parseNodeRegion(const QString& name) {
    struct Rule {
        const char* code;
        const char* label;
        const char* emoji;
        QStringList phrases;
        QStringList codes;
        QStringList shortCn;
    };
    static const QList<Rule> rules{
        {"HK", "香港", "🇭🇰",
         {QStringLiteral("香港"), QStringLiteral("hong kong"), QStringLiteral("hongkong")},
         {QStringLiteral("HK"), QStringLiteral("HKG")},
         {QStringLiteral("港")}},
        {"JP", "日本", "🇯🇵",
         {QStringLiteral("日本"), QStringLiteral("东京"), QStringLiteral("大阪"), QStringLiteral("埼玉"),
          QStringLiteral("名古屋"), QStringLiteral("japan"), QStringLiteral("tokyo"), QStringLiteral("osaka")},
         {QStringLiteral("JP"), QStringLiteral("JPN"), QStringLiteral("TYO"), QStringLiteral("OSA"),
          QStringLiteral("NRT"), QStringLiteral("KIX"), QStringLiteral("HND")},
         {QStringLiteral("日")}},
        {"SG", "新加坡", "🇸🇬",
         {QStringLiteral("新加坡"), QStringLiteral("狮城"), QStringLiteral("新坡"), QStringLiteral("singapore")},
         {QStringLiteral("SG"), QStringLiteral("SGP"), QStringLiteral("SIN")},
         {QStringLiteral("坡")}},
        {"TW", "台湾", "🇹🇼",
         {QStringLiteral("台湾"), QStringLiteral("台灣"), QStringLiteral("台北"), QStringLiteral("新北"),
          QStringLiteral("台中"), QStringLiteral("高雄"), QStringLiteral("taiwan"), QStringLiteral("taipei")},
         {QStringLiteral("TW"), QStringLiteral("TWN"), QStringLiteral("TPE")},
         {QStringLiteral("台")}},
        {"KR", "韩国", "🇰🇷",
         {QStringLiteral("韩国"), QStringLiteral("韓國"), QStringLiteral("首尔"), QStringLiteral("釜山"),
          QStringLiteral("春川"), QStringLiteral("korea"), QStringLiteral("seoul")},
         {QStringLiteral("KR"), QStringLiteral("KOR"), QStringLiteral("ICN"), QStringLiteral("SEL")},
         {QStringLiteral("韩")}},
        {"US", "美国", "🇺🇸",
         {QStringLiteral("美国"), QStringLiteral("美國"), QStringLiteral("洛杉矶"), QStringLiteral("圣何塞"),
          QStringLiteral("硅谷"), QStringLiteral("西雅图"), QStringLiteral("纽约"), QStringLiteral("芝加哥"),
          QStringLiteral("达拉斯"), QStringLiteral("迈阿密"), QStringLiteral("凤凰城"), QStringLiteral("united states"),
          QStringLiteral("america"), QStringLiteral("los angeles"), QStringLiteral("san jose"),
          QStringLiteral("silicon valley"), QStringLiteral("seattle"), QStringLiteral("new york")},
         {QStringLiteral("US"), QStringLiteral("USA"), QStringLiteral("LAX"), QStringLiteral("SJC"),
          QStringLiteral("SEA"), QStringLiteral("NYC"), QStringLiteral("SFO"), QStringLiteral("ORD"),
          QStringLiteral("DFW"), QStringLiteral("MIA")},
         {QStringLiteral("美")}},
        {"UK", "英国", "🇬🇧",
         {QStringLiteral("英国"), QStringLiteral("英國"), QStringLiteral("伦敦"), QStringLiteral("曼彻斯特"),
          QStringLiteral("united kingdom"), QStringLiteral("britain"), QStringLiteral("england"), QStringLiteral("london")},
         {QStringLiteral("UK"), QStringLiteral("GB"), QStringLiteral("GBR"), QStringLiteral("LON"), QStringLiteral("LHR")},
         {QStringLiteral("英")}},
        {"DE", "德国", "🇩🇪",
         {QStringLiteral("德国"), QStringLiteral("德國"), QStringLiteral("法兰克福"), QStringLiteral("柏林"),
          QStringLiteral("慕尼黑"), QStringLiteral("germany"), QStringLiteral("frankfurt"),
          QStringLiteral("berlin"), QStringLiteral("munich")},
         {QStringLiteral("DE"), QStringLiteral("DEU"), QStringLiteral("FRA"), QStringLiteral("BER")},
         {QStringLiteral("德")}}
    };
    const auto trimmed = name.trimmed();
    if (trimmed.isEmpty()) return {QStringLiteral("OTHER"), QStringLiteral("其他")};
    // Pass 1: Emoji flags and explicit country/city phrases.
    for (const auto& rule : rules) {
        if (trimmed.contains(QString::fromUtf8(rule.emoji)))
            return {QString::fromLatin1(rule.code), QString::fromUtf8(rule.label)};
        for (const auto& phrase : rule.phrases) {
            if (trimmed.contains(phrase, Qt::CaseInsensitive))
                return {QString::fromLatin1(rule.code), QString::fromUtf8(rule.label)};
        }
    }
    // Pass 2: ISO/IATA codes bounded by ASCII non-letters so substrings like "node" or "user" never match.
    const auto hasBoundedCode = [&](const QString& code) {
        qsizetype pos = 0;
        while ((pos = trimmed.indexOf(code, pos, Qt::CaseInsensitive)) >= 0) {
            const bool leftOk = pos == 0 || !trimmed[pos - 1].isLetter() || trimmed[pos - 1].unicode() > 127;
            const qsizetype end = pos + code.size();
            const bool rightOk = end >= trimmed.size() || !trimmed[end].isLetter() || trimmed[end].unicode() > 127;
            if (leftOk && rightOk) return true;
            pos += 1;
        }
        return false;
    };
    for (const auto& rule : rules) {
        for (const auto& code : rule.codes) {
            if (hasBoundedCode(code))
                return {QString::fromLatin1(rule.code), QString::fromUtf8(rule.label)};
        }
    }
    // Pass 3: Single-character Chinese region abbreviations (e.g. "港01", "沪日", "广美").
    for (const auto& rule : rules) {
        for (const auto& cn : rule.shortCn) {
            if (trimmed.contains(cn))
                return {QString::fromLatin1(rule.code), QString::fromUtf8(rule.label)};
        }
    }
    return {QStringLiteral("OTHER"), QStringLiteral("其他")};
}
}
QJsonObject singBoxConfig(const Profile& profile, quint16 port, const GameRoutes& gameRoutes) {
    QJsonObject inbound{{"type", "socks"}, {"tag", "game-in"}, {"listen", "127.0.0.1"}, {"listen_port", port},
        {"udp_timeout", QStringLiteral("15m")},
        {"tcp_keep_alive", QStringLiteral("1m")},
        {"tcp_keep_alive_interval", QStringLiteral("15s")}};
    auto outbound = profile.outbound; outbound.insert("tag", "proxy");
    optimizeOutbound(profile.protocol, outbound);
    QJsonArray outbounds{outbound};
    QJsonObject route{{"final", "proxy"}, {"auto_detect_interface", true}};
    if (!gameRoutes.rules.isEmpty() || !gameRoutes.networks.isEmpty()) {
        QJsonObject gameDirect{{"type", "direct"}, {"tag", "game-direct"}};
        optimizeOutbound(Protocol::Direct, gameDirect);
        outbounds.append(gameDirect);
        if (!gameRoutes.rules.isEmpty()) {
            route["rules"] = gameRoutes.rules;
            route["final"] = gameRoutes.fallback;
        } else {
            route["rules"] = QJsonArray{QJsonObject{{"ip_cidr", gameRoutes.networks}, {"action", "route"}, {"outbound", "proxy"}}};
            route["final"] = "game-direct";
        }
    }
    return {{"log", QJsonObject{{"level", "warn"}}}, {"inbounds", QJsonArray{inbound}},
        {"outbounds", outbounds}, {"route", route}};
}
QJsonObject describeProfileMetadata(const QJsonObject& object) {
    const auto key = object.value("protocol").toString().toLower();
    const auto* descriptor = findProtocol(key.toStdString());
    const auto out = object.value("outbound").toObject();
    const auto tlsObj = out.value("tls").toObject();
    const auto transportObj = out.value("transport").toObject();
    const bool udpReady = descriptor && descriptor->profileImplemented && contains(descriptor->planes, Plane::Datagram);

    QString transportLabel = QStringLiteral("TCP");
    if (key == "hysteria" || key == "hysteria2" || key == "tuic") transportLabel = QStringLiteral("QUIC");
    else if (key == "direct") transportLabel = QStringLiteral("Direct");
    else if (key == "socks") transportLabel = QStringLiteral("SOCKS5");
    else if (!transportObj.isEmpty()) {
        const auto t = transportObj.value("type").toString().toLower();
        if (t == "ws") transportLabel = QStringLiteral("WS");
        else if (t == "grpc") transportLabel = QStringLiteral("gRPC");
        else if (t == "http") transportLabel = QStringLiteral("H2");
        else if (t == "httpupgrade") transportLabel = QStringLiteral("HTTPUpgrade");
    }

    QString securityLabel = QStringLiteral("None");
    if (tlsObj.value("reality").toObject().value("enabled").toBool()) securityLabel = QStringLiteral("Reality");
    else if (tlsObj.value("enabled").toBool()) securityLabel = QStringLiteral("TLS");
    else if (key == "shadowsocks" || key == "shadowsocks2022" || key == "vmess") securityLabel = QStringLiteral("AEAD");

    QStringList features;
    if (key == "hysteria2") {
        if (out.contains("server_ports")) features.append(QStringLiteral("端口跳跃"));
        if (out.value("up_mbps").toInt() > 0 || out.value("down_mbps").toInt() > 0) features.append(QStringLiteral("Brutal"));
        if (!out.value("obfs").toObject().value("type").toString().isEmpty()) features.append(QStringLiteral("混淆"));
    } else if (key == "tuic") {
        const auto cc = out.value("congestion_control").toString();
        features.append(cc.isEmpty() ? QStringLiteral("BBR") : cc.toUpper());
        if (out.value("zero_rtt_handshake").toBool()) features.append(QStringLiteral("0-RTT"));
        if (!out.value("udp_relay_mode").toString().isEmpty()) features.append(out.value("udp_relay_mode").toString());
    } else if (key == "vless") {
        if (out.value("flow").toString().contains("vision", Qt::CaseInsensitive)) features.append(QStringLiteral("Vision"));
        if (out.value("packet_encoding").toString() == "xudp" || out.value("packet_encoding").toString().isEmpty())
            features.append(QStringLiteral("XUDP"));
    } else if (key == "anytls") {
        features.append(QStringLiteral("热连接池"));
    }
    if (transportObj.value("max_early_data").toInt() > 0) features.append(QStringLiteral("0-RTT"));
    if (out.value("udp_over_tcp").toBool() || out.value("udp_over_tcp").toObject().value("enabled").toBool())
        features.append(QStringLiteral("UoT"));
    if (tlsObj.value("utls").toObject().value("enabled").toBool() && securityLabel != "Reality")
        features.append(QStringLiteral("uTLS"));
    if (tlsObj.value("insecure").toBool())
        features.append(QStringLiteral("跳过证书校验"));

    QString filterGroup = QStringLiteral("other");
    if (key == "hysteria" || key == "hysteria2" || key == "tuic") filterGroup = QStringLiteral("quic");
    else if (key == "vless") filterGroup = QStringLiteral("vless");
    else if (key == "trojan" || key == "anytls") filterGroup = QStringLiteral("trojan");
    else if (key == "shadowsocks" || key == "shadowsocks2022") filterGroup = QStringLiteral("ss");
    else if (key == "vmess") filterGroup = QStringLiteral("vmess");

    int gameTier = 0;
    if (udpReady) {
        if (key == "hysteria2" || key == "tuic" || key == "shadowsocks2022" || key == "trojan" ||
            (key == "vless" && (securityLabel == "Reality" || features.contains(QStringLiteral("Vision")))))
            gameTier = 3;
        else if (key == "direct")
            gameTier = 1;
        else
            gameTier = 2;
    }

    QStringList summaryParts;
    summaryParts.append(transportLabel);
    if (securityLabel != "None") summaryParts.append(securityLabel);
    for (int i = 0; i < features.size() && i < 3; ++i) summaryParts.append(features[i]);

    QJsonArray featureArray;
    for (const auto& f : features) featureArray.append(f);
    const auto regionInfo = parseNodeRegion(object.value("name").toString());
    return {
        {"transport", transportLabel},
        {"security", securityLabel},
        {"features", featureArray},
        {"summary", summaryParts.join(QStringLiteral(" · "))},
        {"filterGroup", filterGroup},
        {"gameTier", gameTier},
        {"udpReady", udpReady},
        {"region", regionInfo.label},
        {"regionCode", regionInfo.code}
    };
}
QJsonObject protocolCatalog() {
    QJsonArray items;
    for (const auto& entry : protocols()) {
        const bool udpReady = entry.profileImplemented && contains(entry.planes, Plane::Datagram);
        const bool recommended = entry.id == Protocol::Hysteria2 || entry.id == Protocol::Tuic5 ||
            entry.id == Protocol::Vless || entry.id == Protocol::Shadowsocks2022 || entry.id == Protocol::Trojan;
        items.append(QJsonObject{{"name", QString::fromUtf8(entry.name.data(), qsizetype(entry.name.size()))},
            {"key", QString::fromUtf8(entry.configType.data(), qsizetype(entry.configType.size()))},
            {"available", udpReady},
            {"recommended", recommended},
            {"transport", protocolTransportTag(entry.id)},
            {"optimization", protocolOptimizationHint(entry.id)},
            {"ipTunnel", contains(entry.planes, Plane::IpTunnel)},
            {"status", !entry.profileImplemented ? "待适配" : !contains(entry.planes, Plane::Datagram) ? "仅 TCP（不适合游戏 UDP）" : "已优化 · 支持游戏 UDP"}});
    }
    return {{"protocols", items}};
}
}
