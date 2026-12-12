#include "Subscription.hpp"
#include "Profile.hpp"
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#include <QStringDecoder>
#include <QUrl>
#include <QUrlQuery>
#include <yaml-cpp/yaml.h>
#include <cmath>
#include <initializer_list>
#include <stdexcept>

namespace netch {
namespace {
QString stripInvisible(QString value) {
    static const QRegularExpression invisibleRe(QStringLiteral(R"([\x{FEFF}\x{200B}-\x{200D}\x{2060}])"));
    value.remove(invisibleRe);
    return value;
}
QString text(const QJsonValue& v) {
    return v.isString() ? v.toString() : v.isDouble() ? QString::number(v.toDouble(), 'g', 16) : QString{};
}
bool flag(const QJsonValue& v) { return v.toBool() || text(v) == "1" || text(v).compare("true", Qt::CaseInsensitive) == 0; }
int number(const QJsonValue& v, int fallback = 0) {
    bool ok{}; const auto d = text(v).toDouble(&ok);
    return ok && std::isfinite(d) && d >= 0 && d <= 2147483647 && d == int(d) ? int(d) : fallback;
}
int bandwidthMbps(const QJsonValue& v, int fallback = 0) {
    auto s = text(v).trimmed();
    if (s.isEmpty()) return fallback;
    static const QRegularExpression unitRe(R"(^([0-9]+(?:\.[0-9]+)?)\s*(?:mbps|m)?$)", QRegularExpression::CaseInsensitiveOption);
    const auto m = unitRe.match(s);
    if (!m.hasMatch()) return fallback;
    bool ok{}; const auto d = m.captured(1).toDouble(&ok);
    return ok && std::isfinite(d) && d > 0 && d <= 100000 ? std::max(1, int(std::round(d))) : fallback;
}
QString normalizeDurationSeconds(QString value) {
    value = value.trimmed();
    if (value.isEmpty()) return {};
    static const QRegularExpression digitsOnly(QStringLiteral("^[0-9]+$"));
    return digitsOnly.match(value).hasMatch() ? value + QStringLiteral("s") : value;
}
QString decode64(QString value) {
    value = stripInvisible(std::move(value));
    value.remove(QRegularExpression("\\s"));
    if (value.isEmpty() || value.size() % 4 == 1) return {};
    value.replace('-', '+'); value.replace('_', '/');
    const auto decoded = QByteArray::fromBase64Encoding(value.toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
    if (!decoded) return {};
    QStringDecoder decoder(QStringDecoder::Utf8);
    const QString result = decoder.decode(decoded.decoded);
    return decoder.hasError() ? QString{} : result;
}
QString protocolKey(QString type, const QJsonObject& out) {
    if (type == "ss") type = "shadowsocks";
    if (type == "socks5") type = "socks";
    if (type == "hy2") type = "hysteria2";
    if (type == "shadowsocks" && out["method"].toString().startsWith("2022-")) type = "shadowsocks2022";
    return type;
}
QJsonArray strings(QString value) {
    QJsonArray result;
    for (const auto& item : value.split(',', Qt::SkipEmptyParts)) {
        const auto trimmed = item.trimmed();
        if (!trimmed.isEmpty()) result.append(trimmed);
    }
    return result;
}
QJsonArray stringList(const QJsonValue& value) {
    if (!value.isArray()) return strings(text(value));
    QJsonArray result;
    for (const auto& item : value.toArray()) {
        const auto itemText = text(item).trimmed();
        if (!itemText.isEmpty()) result.append(itemText);
    }
    return result;
}
QJsonObject tls(QString sni, bool insecure, QString fp = {}, QJsonArray alpn = {}, QJsonObject reality = {}) {
    QJsonObject t{{"enabled", true}};
    if (!sni.isEmpty()) t["server_name"] = sni;
    if (insecure) t["insecure"] = true;
    if (!fp.isEmpty()) t["utls"] = QJsonObject{{"enabled", true}, {"fingerprint", fp}};
    if (!alpn.isEmpty()) t["alpn"] = alpn;
    if (!reality.isEmpty()) { reality["enabled"] = true; t["reality"] = reality; }
    return t;
}
// Reject unsupported carriers instead of silently dialing a different transport.
bool transport(QJsonObject& out, QString type, QString path, QString host, QString service, QJsonObject headers = {}) {
    if (type.isEmpty() || type == "tcp" || type == "raw" || type == "none") return true;
    if (type == "h2") type = "http";
    if (type != "ws" && type != "grpc" && type != "http" && type != "httpupgrade") return false;
    QJsonObject t{{"type", type}};
    if (type == "grpc") t["service_name"] = service;
    else {
        if (type == "ws" && !path.isEmpty()) {
            static const QRegularExpression edRe(R"(([?&])ed=([0-9]{1,5})(&|$))");
            const auto edMatch = edRe.match(path);
            if (edMatch.hasMatch()) {
                const int ed = qBound(1, edMatch.captured(2).toInt(), 8192);
                t["max_early_data"] = ed;
                t["early_data_header_name"] = QStringLiteral("Sec-WebSocket-Protocol");
                if (edMatch.captured(1) == "?" && edMatch.captured(3).isEmpty()) path.remove(edMatch.capturedStart(0), edMatch.capturedLength(0));
                else if (edMatch.captured(1) == "?" && edMatch.captured(3) == "&") path.replace(edMatch.capturedStart(0), edMatch.capturedLength(0), QStringLiteral("?"));
                else path.remove(edMatch.capturedStart(0), edMatch.capturedLength(0) - edMatch.captured(3).size());
            }
        }
        if (!path.isEmpty()) t["path"] = path;
        if (type == "http") { if (!host.isEmpty()) t["host"] = strings(host); }
        else { if (!host.isEmpty()) headers["Host"] = host; if (!headers.isEmpty()) t["headers"] = headers; }
    }
    out["transport"] = t; return true;
}
QJsonObject wrap(QString name, QString type, QJsonObject out) {
    if (name.trimmed().isEmpty() && !out.value("server").toString().isEmpty())
        name = out.value("server").toString() + (out.contains("server_port") ? ":" + QString::number(out.value("server_port").toInt()) : QString{});
    return {{"name", name.left(256)}, {"protocol", protocolKey(type, out)}, {"outbound", out}};
}
QJsonObject share(QString line, QString& error) {
    line = stripInvisible(std::move(line)).trimmed();
    const auto schemeEnd = line.indexOf("://");
    if (schemeEnd < 1) {
        error = QStringLiteral("分享链接格式无效（缺少协议头 ://）");
        return {};
    }
    if (line.size() > 64 * 1024) {
        error = QStringLiteral("分享链接长度超过 64 KiB 上限");
        return {};
    }
    auto type = line.left(schemeEnd).toLower();
    auto payload = line.mid(schemeEnd + 3);
    if (type == "vmess") {
        QString fragmentRemark;
        auto decodedVmess = decode64(payload);
        if (decodedVmess.isEmpty() && payload.contains('#')) {
            decodedVmess = decode64(payload.section('#', 0, 0));
            fragmentRemark = QUrl::fromPercentEncoding(payload.section('#', 1).toUtf8()).trimmed();
        }
        QJsonParseError jsonError;
        const auto doc = QJsonDocument::fromJson(decodedVmess.toUtf8(), &jsonError);
        if (decodedVmess.isEmpty() || jsonError.error != QJsonParseError::NoError || !doc.isObject()) {
            error = QStringLiteral("VMess 链接 Base64 或 JSON 解析失败");
            return {};
        }
        const auto m = doc.object();
        QJsonObject o{{"type", "vmess"}, {"server", text(m["add"]).trimmed()}, {"server_port", number(m["port"])},
            {"uuid", text(m["id"]).trimmed()}, {"security", text(m["scy"]).isEmpty() ? "auto" : text(m["scy"]).trimmed()},
            {"alter_id", number(m["aid"])}};
        const auto pe = text(m["packet_encoding"]).trimmed();
        if (pe == "xudp" || pe == "packetaddr") o["packet_encoding"] = pe;
        const auto headerType = text(m["type"]).trimmed();
        if (!headerType.isEmpty() && headerType.compare("none", Qt::CaseInsensitive) != 0) {
            error = QStringLiteral("VMess 暂不支持伪装类型: %1").arg(headerType);
            return {};
        }
        const auto net = text(m["net"]).trimmed().toLower();
        if (!transport(o, net, text(m["path"]), text(m["host"]), text(m["path"]))) {
            error = QStringLiteral("VMess 暂不支持传输协议: %1").arg(net);
            return {};
        }
        const auto tlsRaw = text(m["tls"]).trimmed();
        const bool tlsEnabled = flag(m["tls"]) || tlsRaw.compare("tls", Qt::CaseInsensitive) == 0;
        const bool tlsDisabled = !tlsEnabled && (m["tls"].isUndefined() || m["tls"].isNull() || m["tls"] == QJsonValue(false)
            || tlsRaw.isEmpty() || tlsRaw == "0" || tlsRaw.compare("false", Qt::CaseInsensitive) == 0
            || tlsRaw.compare("none", Qt::CaseInsensitive) == 0);
        if (!tlsEnabled && !tlsDisabled) {
            error = QStringLiteral("VMess TLS 参数无效: %1").arg(tlsRaw);
            return {};
        }
        if (tlsEnabled) {
            auto sni = text(m["sni"]).trimmed();
            if (sni.isEmpty()) sni = text(m["host"]).section(',', 0, 0).trimmed();
            const bool insecure = flag(m["allowInsecure"]) || flag(m["insecure"]) || flag(m["skip-cert-verify"]);
            o["tls"] = tls(sni, insecure, text(m["fp"]).trimmed(), stringList(m["alpn"]));
        }
        auto ps = text(m["ps"]).trimmed();
        if (ps.isEmpty()) ps = fragmentRemark;
        return wrap(ps, type, o);
    }
    if (type != "ss" && type != "shadowsocks" && type != "socks" && type != "socks5" && type != "vless" &&
        type != "trojan" && type != "anytls" && type != "hysteria" && type != "hy2" && type != "hysteria2" &&
        type != "tuic") {
        error = QStringLiteral("暂不支持的协议: %1").arg(type);
        return {};
    }
    if (type == "ss") {
        const auto hashIdx = payload.indexOf('#');
        const auto beforeHash = hashIdx >= 0 ? payload.left(hashIdx) : payload;
        const auto fragment = hashIdx >= 0 ? payload.mid(hashIdx) : QString{};
        if (!beforeHash.contains('@')) {
            const auto qIdx = beforeHash.indexOf('?');
            auto encodedPart = qIdx >= 0 ? beforeHash.left(qIdx) : beforeHash;
            const auto queryPart = qIdx >= 0 ? beforeHash.mid(qIdx) : QString{};
            QString slashPart;
            if (encodedPart.endsWith('/')) {
                encodedPart.chop(1);
                slashPart = QStringLiteral("/");
            }
            const auto decodedSs = decode64(encodedPart);
            if (decodedSs.isEmpty()) {
                error = QStringLiteral("Shadowsocks 链接 Base64 解码失败");
                return {};
            }
            payload = decodedSs + slashPart + queryPart + fragment;
        }
    }
    QString authorityPorts;
    const bool hy2 = type == "hy2" || type == "hysteria2";
    if (hy2) {
        // Hysteria 2 extends URI authority ports with lists and ranges.
        static const QRegularExpression authority(R"(^(?:[^/?#]*@)?(?:\[[^\]]+\]|[^:/?#]+):([0-9,:-]+)(?=[/?#]|$))");
        const auto match = authority.match(payload);
        const auto ports = match.captured(1);
        if (ports.contains(',') || ports.contains('-')) {
            authorityPorts = ports;
            payload.remove(match.capturedStart(1) - 1, ports.size() + 1);
        }
    }
    const QUrl url(type + "://" + payload, QUrl::TolerantMode);
    const auto port = url.port(hy2 ? 443 : -1);
    auto host = url.host().trimmed();
    if (host.startsWith('[') && host.endsWith(']') && host.size() > 2) host = host.mid(1, host.size() - 2);
    if (!url.isValid() || host.isEmpty() || port < 1) {
        error = QStringLiteral("节点地址或端口无效");
        return {};
    }
    const QUrlQuery query(url);
    const auto queryItems = query.queryItems(QUrl::FullyDecoded);
    const auto q = [&](std::initializer_list<const char*> keys) -> QString {
        for (const char* key : keys) {
            const QLatin1String k(key);
            for (const auto& item : queryItems)
                if (item.first == k && !item.second.isEmpty()) return item.second;
        }
        for (const char* key : keys) {
            const QLatin1String k(key);
            for (const auto& item : queryItems)
                if (item.first.compare(k, Qt::CaseInsensitive) == 0 && !item.second.isEmpty()) return item.second;
        }
        return {};
    };
    const auto userInfo = QUrl::fromPercentEncoding(url.userInfo(QUrl::FullyEncoded).toUtf8());
    auto user = url.userName(QUrl::FullyDecoded);
    auto password = url.password(QUrl::FullyDecoded);
    if (password.isEmpty() && userInfo.contains(':')) {
        const auto colon = userInfo.indexOf(':');
        user = userInfo.left(colon);
        password = userInfo.mid(colon + 1);
    }
    type = protocolKey(type, {});
    QJsonObject out{{"type", type}, {"server", host}, {"server_port", port}};
    if (type == "shadowsocks") {
        auto credentials = userInfo;
        if (!credentials.contains(':')) credentials = decode64(credentials);
        const auto colon = credentials.indexOf(':');
        if (!q({"plugin"}).isEmpty()) {
            error = QStringLiteral("Shadowsocks 暂不支持 SIP003 插件参数");
            return {};
        }
        if (colon < 1) {
            error = QStringLiteral("Shadowsocks 缺少有效的加密方式或密码");
            return {};
        }
        out["method"] = credentials.left(colon); out["password"] = credentials.mid(colon + 1);
        if (flag(q({"uot", "udp-over-tcp", "udp_over_tcp", "udpOverTcp"}))) out["udp_over_tcp"] = true;
    } else if (type == "socks") {
        out["version"] = "5";
        if (!user.isEmpty()) out["username"] = user;
        if (!password.isEmpty()) out["password"] = password;
    } else if (type == "vless" || type == "trojan" || type == "anytls" || type == "hysteria" || type == "hysteria2" || type == "tuic") {
        if (type == "vless" || type == "tuic") out["uuid"] = user;
        if (type == "tuic") out["password"] = password;
        else if (type != "vless" && type != "hysteria") out["password"] = userInfo;
        if (type == "hysteria") {
            if (!q({"auth"}).isEmpty()) out["auth_str"] = q({"auth"});
            if (!q({"obfsParam"}).isEmpty()) out["obfs"] = q({"obfsParam"});
            if (!q({"obfs"}).isEmpty() && q({"obfs"}) != "xplus") {
                error = QStringLiteral("Hysteria 1 暂不支持混淆类型: %1").arg(q({"obfs"}));
                return {};
            }
            if (!q({"protocol"}).isEmpty() && q({"protocol"}) != "udp") {
                error = QStringLiteral("Hysteria 1 暂不支持传输模式: %1").arg(q({"protocol"}));
                return {};
            }
            out["up_mbps"] = bandwidthMbps(q({"upmbps"}), 10); out["down_mbps"] = bandwidthMbps(q({"downmbps"}), 100);
        }
        if (hy2) {
            const auto ranges = authorityPorts.isEmpty() ? q({"mport"}) : authorityPorts;
            if (!ranges.isEmpty()) {
                const auto ports = normalizeHysteriaPorts(ranges);
                if (ports.isEmpty()) {
                    error = QStringLiteral("Hysteria 2 端口跳跃范围无效");
                    return {};
                }
                out["server_ports"] = ports;
            }
            const auto rawHop = q({"hopInterval", "hop-interval", "hop_interval"});
            if (!rawHop.isEmpty()) out["hop_interval"] = normalizeDurationSeconds(rawHop);
            const auto obfs = q({"obfs"});
            if (!obfs.isEmpty() && obfs != "none") out["obfs"] = QJsonObject{{"type", obfs}, {"password", q({"obfs-password", "obfs_password", "obfsPassword"})}};
            const int up = bandwidthMbps(q({"upmbps", "up"}), 0);
            const int down = bandwidthMbps(q({"downmbps", "down"}), 0);
            if (up > 0) out["up_mbps"] = up;
            if (down > 0) out["down_mbps"] = down;
        }
        if (type == "tuic") {
            const auto cc = q({"congestion_control", "congestion-control", "congestionControl"});
            if (!cc.isEmpty()) out["congestion_control"] = cc;
            const auto urm = q({"udp_relay_mode", "udp-relay-mode", "udpRelayMode"});
            if (!urm.isEmpty()) out["udp_relay_mode"] = urm;
            if (flag(q({"reduce_rtt", "reduce-rtt", "reduceRtt", "zero_rtt_handshake", "zero-rtt-handshake"}))) out["zero_rtt_handshake"] = true;
            if (flag(q({"disable_sni", "disable-sni", "disableSni"}))) {
                error = QStringLiteral("TUIC 暂不支持 disable_sni");
                return {};
            }
        }
        const auto security = q({"security"}).toLower();
        if (type == "vless") {
            const auto encryption = q({"encryption"});
            if (!encryption.isEmpty() && encryption != "none") {
                error = QStringLiteral("VLESS 暂不支持加密方式: %1").arg(encryption);
                return {};
            }
            if (!security.isEmpty() && security != "none" && security != "tls" && security != "reality") {
                error = QStringLiteral("VLESS 暂不支持传输安全类型: %1").arg(security);
                return {};
            }
            if (!q({"flow"}).isEmpty()) out["flow"] = q({"flow"});
            out["packet_encoding"] = "xudp";
        }
        const auto carrier = q({"type"}).toLower();
        const auto headerType = q({"headerType", "header_type"});
        if (!headerType.isEmpty() && headerType.compare("none", Qt::CaseInsensitive) != 0) {
            error = QStringLiteral("暂不支持传输伪装类型: %1").arg(headerType);
            return {};
        }
        const auto serviceName = q({"serviceName", "service_name", "service-name"});
        if (!transport(out, carrier, q({"path"}), q({"host"}), serviceName)) {
            error = QStringLiteral("暂不支持的传输协议: %1").arg(carrier);
            return {};
        }
        if (carrier == "ws" && !q({"ed"}).isEmpty()) {
            const int ed = qBound(1, number(q({"ed"}), 0), 8192);
            if (ed > 0) {
                auto tr = out.value("transport").toObject();
                if (!tr.contains("max_early_data")) {
                    tr["max_early_data"] = ed;
                    tr["early_data_header_name"] = QStringLiteral("Sec-WebSocket-Protocol");
                    out["transport"] = tr;
                }
            }
        }
        if (type != "vless" || security == "tls" || security == "reality") {
            QJsonObject reality;
            if (security == "reality") reality = {{"public_key", q({"pbk"})}, {"short_id", q({"sid"})}};
            const auto rawFp = q({"fp", "fingerprint"});
            const auto fingerprint = security == "reality" && rawFp.isEmpty() ? QStringLiteral("chrome") : rawFp;
            const bool insecure = flag(q({"insecure", "allowInsecure", "allow_insecure", "skip-cert-verify", "skip_cert_verify", "skipCertVerify"}));
            auto t = tls(q({"sni", "peer", "serverName", "servername"}), insecure,
                hy2 ? QString{} : fingerprint, strings(q({"alpn"})), reality);
            // Official URI pins are whole-certificate hashes, not sing-box SPKI hashes.
            const auto pin = q({"pinSHA256", "pin-sha256"});
            if (hy2 && !pin.isEmpty()) out["netch_certificate_pin"] = pin;
            out["tls"] = t;
        }
    } else {
        error = QStringLiteral("暂不支持的协议: %1").arg(type);
        return {};
    }
    return wrap(url.fragment(QUrl::FullyDecoded), type, out);
}

QJsonObject clash(const QJsonObject& c, QString& error) {
    const auto rawType = text(c["type"]).trimmed();
    auto type = protocolKey(rawType, {});
    QJsonObject out{{"type", type}, {"server", text(c["server"]).trimmed()}, {"server_port", number(c["port"])}};
    // These options require an adapter or semantics that are not migrated yet.
    for (const auto& key : {"dialer-proxy", "plugin", "smux", "ech-opts", "ports", "ip-version", "tfo", "mptcp", "interface-name", "routing-mark"}) {
        if (type == "hysteria2" && QByteArrayView(key) == "ports") continue;
        const auto v = c.value(key);
        const bool disabled = v.isUndefined() || v.isNull() || v == QJsonValue(false) ||
            (v.isString() && (v.toString().isEmpty() || v.toString().compare("false", Qt::CaseInsensitive) == 0));
        if (!disabled) {
            error = QStringLiteral("节点包含暂不支持的选项: %1").arg(QLatin1String(key));
            return {};
        }
    }
    if (c.contains("udp") && !flag(c["udp"])) {
        error = QStringLiteral("游戏加速要求节点启用 UDP（当前 udp=false）");
        return {};
    }
    if (type == "shadowsocks") {
        out["method"] = text(c["cipher"]); out["password"] = text(c["password"]);
        if (flag(c["udp-over-tcp"])) out["udp_over_tcp"] = true;
    }
    else if (type == "socks") {
        out["version"] = "5";
        if (c.contains("username")) out["username"] = text(c["username"]);
        if (c.contains("password")) out["password"] = text(c["password"]);
        if (flag(c["tls"])) {
            error = QStringLiteral("SOCKS5 节点暂不支持启用 TLS");
            return {};
        }
    } else if (type == "vless" || type == "vmess" || type == "trojan" || type == "anytls" || type == "tuic" || type == "hysteria" || type == "hysteria2") {
        if (type == "vless" || type == "vmess" || type == "tuic") out["uuid"] = text(c["uuid"]);
        if (type != "vless" && type != "vmess" && type != "hysteria") out["password"] = text(c["password"]);
        if (type == "vmess") {
            out["security"] = text(c["cipher"]).isEmpty() ? "auto" : text(c["cipher"]); out["alter_id"] = number(c["alterId"]);
            const auto pe = text(c["packet-encoding"]);
            if (pe == "xudp" || pe == "packetaddr") out["packet_encoding"] = pe;
        }
        if (type == "vless") { if (c.contains("flow")) out["flow"] = text(c["flow"]); out["packet_encoding"] = "xudp"; }
        if (type == "tuic") {
            if (c.contains("token") || flag(c["disable-sni"])) {
                error = QStringLiteral("TUIC 节点不支持 v4 token 或 disable-sni");
                return {}; // TUIC v4 is not v5.
            }
            for (const auto& pair : {std::pair{"congestion-controller", "congestion_control"}, {"udp-relay-mode", "udp_relay_mode"}})
                if (c.contains(pair.first)) out[pair.second] = text(c[pair.first]);
            if (c.contains("reduce-rtt")) out["zero_rtt_handshake"] = flag(c["reduce-rtt"]);
        }
        if (type == "hysteria") {
            if (c.contains("auth-str")) out["auth_str"] = text(c["auth-str"]);
            if (c.contains("obfs")) out["obfs"] = text(c["obfs"]);
            if (c.contains("protocol") && text(c["protocol"]) != "udp") {
                error = QStringLiteral("Hysteria 1 暂不支持传输模式: %1").arg(text(c["protocol"]));
                return {};
            }
            out["up_mbps"] = bandwidthMbps(c["up"], 10); out["down_mbps"] = bandwidthMbps(c["down"], 100);
        }
        if (type == "hysteria2") {
            const auto ranges = text(c["ports"]);
            if (!ranges.isEmpty()) {
                const auto ports = normalizeHysteriaPorts(ranges);
                if (ports.isEmpty()) {
                    error = QStringLiteral("Hysteria 2 端口跳跃范围无效");
                    return {};
                }
                out["server_ports"] = ports;
            }
            const auto interval = normalizeDurationSeconds(text(c["hop-interval"]));
            if (!interval.isEmpty()) out["hop_interval"] = interval;
            const auto obfs = text(c["obfs"]);
            if (!obfs.isEmpty() && obfs != "none") out["obfs"] = QJsonObject{{"type", obfs}, {"password", text(c["obfs-password"])}};
            const int up = bandwidthMbps(c["up"], 0);
            const int down = bandwidthMbps(c["down"], 0);
            if (up > 0) out["up_mbps"] = up;
            if (down > 0) out["down_mbps"] = down;
        }
        const auto network = text(c["network"]).trimmed().toLower();
        const auto opts = c[network + "-opts"].toObject();
        const auto host = text(opts["headers"].toObject()["Host"]);
        if (!transport(out, network, text(opts["path"]), host, text(opts["grpc-service-name"]), opts["headers"].toObject())) {
            error = QStringLiteral("暂不支持的传输协议: %1").arg(network);
            return {};
        }
        if (network == "ws") {
            auto tr = out.value("transport").toObject();
            if (flag(opts["v2ray-http-upgrade"])) {
                error = QStringLiteral("WS 节点暂不支持 v2ray-http-upgrade");
                return {};
            }
            if (opts.contains("max-early-data")) tr["max_early_data"] = number(opts["max-early-data"]);
            if (opts.contains("early-data-header-name")) tr["early_data_header_name"] = text(opts["early-data-header-name"]);
            out["transport"] = tr;
        }
        if ((type != "vless" && type != "vmess") || flag(c["tls"])) {
            const auto ro = c["reality-opts"].toObject();
            QJsonObject reality;
            if (!ro.isEmpty()) reality = {{"public_key", text(ro["public-key"])}, {"short_id", text(ro["short-id"])}};
            const auto fingerprint = !reality.isEmpty() && text(c["client-fingerprint"]).isEmpty() ? QStringLiteral("chrome") : text(c["client-fingerprint"]);
            const auto alpn = stringList(c["alpn"]);
            out["tls"] = tls(text(c["servername"]).isEmpty() ? text(c["sni"]) : text(c["servername"]), flag(c["skip-cert-verify"]),
                type == "hysteria2" ? QString{} : fingerprint, alpn, reality);
        }
    } else {
        error = rawType.isEmpty() ? QStringLiteral("节点缺少协议类型") : QStringLiteral("暂不支持的协议: %1").arg(rawType);
        return {};
    }
    return wrap(text(c["name"]), type, out);
}
QJsonValue yamlValue(const YAML::Node& n, int depth, int& budget) {
    if (--budget < 0 || depth > 32) throw std::runtime_error("YAML complexity limit");
    if (n.IsNull()) return QJsonValue::Null;
    if (n.IsSequence()) { QJsonArray a; for (const auto& v : n) a.append(yamlValue(v, depth + 1, budget)); return a; }
    if (n.IsMap()) {
        QJsonObject o;
        for (const auto& v : n) {
            if (!v.first.IsScalar()) throw std::runtime_error("YAML key");
            const auto k = QString::fromStdString(v.first.Scalar());
            if (o.contains(k)) throw std::runtime_error("Duplicate YAML key");
            o[k] = yamlValue(v.second, depth + 1, budget);
        }
        return o;
    }
    if (n.IsScalar()) {
        // Convert fields by schema later. Numeric-looking passwords/short IDs
        // must retain leading zeros and cannot pass through a floating point value.
        return QString::fromStdString(n.Scalar());
    }
    throw std::runtime_error("YAML value");
}
}
QJsonObject profileObject(const Profile& p) {
    const auto& d = describe(p.protocol);
    return {{"name", p.name}, {"protocol", QString::fromUtf8(d.configType.data(), qsizetype(d.configType.size()))}, {"outbound", p.outbound}};
}
QString nodeIdentity(const QJsonObject& p) {
    return QString::fromLatin1(QCryptographicHash::hash(QJsonDocument(p["outbound"].toObject()).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256).toHex());
}
bool validSubscriptionUrl(const QString& value) {
    const QUrl u(value, QUrl::StrictMode);
    return value.size() <= 4096 && u.isValid() && (u.scheme() == "https" || u.scheme() == "http") && !u.host().isEmpty() && u.userInfo().isEmpty() && u.fragment().isEmpty();
}
SubscriptionResult parseSubscription(const QByteArray& bytes, const QMap<QString, QString>& headers) {
    SubscriptionResult result;
    if (bytes.size() > subscriptionBodyLimit) { result.error = QStringLiteral("订阅超过 4 MiB 上限"); return result; }
    QStringDecoder decoder(QStringDecoder::Utf8);
    QString content = decoder.decode(bytes);
    if (decoder.hasError()) { result.error = QStringLiteral("订阅不是 UTF-8 文本"); return result; }
    content = stripInvisible(std::move(content)).trimmed();
    const auto decoded = decode64(content);
    if (!decoded.isEmpty()) content = stripInvisible(decoded).trimmed();
    QMap<QString, QString> meta;
    const auto lines = content.split('\n');
    for (qsizetype i = 0; i < qMin(qsizetype(10), lines.size()); ++i) {
        auto l = lines[i].trimmed(); if (l.startsWith('#')) l.remove(0, 1); else if (l.startsWith("//")) l.remove(0, 2); else continue;
        const auto colon = l.indexOf(':'); if (colon > 0) meta[l.left(colon).trimmed().toLower()] = l.mid(colon + 1).trimmed();
    }
    for (auto i = headers.cbegin(); i != headers.cend(); ++i)
        if (!i.value().trimmed().isEmpty()) meta[i.key().toLower()] = i.value().trimmed();
    auto title = meta.value("profile-title");
    if (title.startsWith("base64:", Qt::CaseInsensitive)) title = decode64(title.mid(7));
    if (title.isEmpty()) {
        const auto disposition = meta.value("content-disposition");
        const auto extended = QRegularExpression("filename\\*\\s*=\\s*(?:[^']*'[^']*')?([^;]+)", QRegularExpression::CaseInsensitiveOption).match(disposition);
        const auto plain = QRegularExpression("filename\\s*=\\s*(?:\"([^\"]*)\"|([^;]+))", QRegularExpression::CaseInsensitiveOption).match(disposition);
        if (extended.hasMatch()) title = QUrl::fromPercentEncoding(extended.captured(1).trimmed().remove('"').toUtf8());
        else if (plain.hasMatch()) title = plain.captured(1).isEmpty() ? plain.captured(2).trimmed() : plain.captured(1);
    }
    if (!title.isEmpty()) result.metadata["title"] = title.left(256);
    QJsonObject usage;
    for (const auto& item : meta.value("subscription-userinfo").split(';')) {
        const auto key = item.section('=', 0, 0).trimmed().toLower();
        if (key != "upload" && key != "download" && key != "total" && key != "expire") continue;
        bool ok{}; const auto v = item.section('=', 1).trimmed().toDouble(&ok);
        if (ok && std::isfinite(v) && v >= 0 && v < 9.22e18) usage[key] = std::floor(v);
    }
    if (usage.contains("upload") && usage.contains("download")) result.metadata["usage"] = usage;
    QSet<QString> seen;
    QStringList skipReasons;
    auto recordSkip = [&](const QString& reason) {
        ++result.skipped;
        if (!reason.isEmpty() && skipReasons.size() < 3 && !skipReasons.contains(reason))
            skipReasons.append(reason);
    };
    auto append = [&](QJsonObject object, const QString& rejectReason = {}) {
        if (result.nodes.size() >= subscriptionNodeLimit) {
            recordSkip(QStringLiteral("超过单次导入节点数量上限（%1）").arg(subscriptionNodeLimit));
            return;
        }
        if (object.isEmpty()) {
            recordSkip(rejectReason);
            return;
        }
        const auto parsed = parseProfile(object, ProfileUse::Catalog);
        if (!parsed) {
            recordSkip(parsed.error);
            return;
        }
        if (QJsonDocument(object).toJson(QJsonDocument::Compact).size() > 64 * 1024) {
            recordSkip(QStringLiteral("单个节点配置超过 64 KiB 上限"));
            return;
        }
        object = profileObject(parsed.profile);
        const auto id = nodeIdentity(object);
        if (seen.contains(id)) return;
        seen.insert(id); object["id"] = id; result.nodes.append(object);
    };
    if (content.startsWith('{') || content.startsWith('[')) {
        QJsonParseError e; const auto doc = QJsonDocument::fromJson(content.toUtf8(), &e);
        if (e.error != QJsonParseError::NoError) result.error = QStringLiteral("订阅 JSON 格式无效");
        else if (doc.isObject() && doc.object().contains("protocol")) append(doc.object());
        else {
            const auto root = doc.object();
            const bool isClash = root.contains("proxies");
            const auto list = doc.isArray() ? doc.array() : root.value(isClash ? "proxies" : "outbounds").toArray();
            for (const auto& v : list) {
                QString reason;
                if (isClash) {
                    const auto obj = clash(v.toObject(), reason);
                    append(obj, reason);
                } else if (v.toObject().contains("protocol")) {
                    append(v.toObject());
                } else {
                    const auto o = v.toObject();
                    append(wrap(o["tag"].toString(), o["type"].toString(), o));
                }
            }
        }
    } else if (content.contains(QRegularExpression("(?:^|\\n)\\s*(?:proxies|proxy-providers):"))) {
        try {
            // Decode only inline proxies. Provider URLs, rules, listeners and scripts are never executed.
            const auto root = YAML::Load(content.toStdString());
            const auto list = root["proxies"];
            if (list && list.IsSequence()) {
                int budget = 100000;
                for (const auto& v : list) {
                    QString reason;
                    const auto obj = clash(yamlValue(v, 0, budget).toObject(), reason);
                    append(obj, reason);
                }
            } else if (root["proxy-providers"] && !list) {
                result.error = QStringLiteral("Clash YAML 未包含 proxies 节点列表（不支持仅引用外部 proxy-providers）");
            }
        } catch (...) { result.error = QStringLiteral("Clash YAML 无效或复杂度超过上限"); result.nodes = {}; }
    } else {
        for (const auto& line : lines) {
            const auto l = line.trimmed();
            if (!l.isEmpty() && !l.startsWith('#') && !l.startsWith("//")) {
                QString reason;
                const auto obj = share(l, reason);
                append(obj, reason);
            }
        }
    }
    if (result.nodes.isEmpty() && result.error.isEmpty()) {
        if (result.skipped > 0 && !skipReasons.isEmpty())
            result.error = QStringLiteral("未找到可用节点，已跳过 %1 条（%2）").arg(result.skipped).arg(skipReasons.join(QStringLiteral("；")));
        else if (content.trimmed().isEmpty())
            result.error = QStringLiteral("内容为空，未包含任何节点");
        else
            result.error = QStringLiteral("未识别到可导入的节点或订阅格式（支持分享链接、Base64 与 Clash YAML）");
    }
    return result;
}
}
