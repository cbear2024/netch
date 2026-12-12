#include "StunProbe.hpp"
#include <QNetworkDatagram>
#include <QHostInfo>
#include <QRandomGenerator>
#include <algorithm>

namespace {
constexpr int lossSampleCount = 10;
constexpr int lossSampleIntervalMs = 1000;
constexpr int latencyIntervalMs = 10000;

auto bytes(const QByteArray& data) { return std::as_bytes(std::span(data.constData(), size_t(data.size()))); }
unsigned field(const QByteArray& data, qsizetype offset) {
    return (unsigned(uchar(data[offset])) << 8) | uchar(data[offset + 1]);
}
QString mappedAddress(const QByteArray& response, const QByteArray& request) {
    if (response.size() < 20 || field(response, 0) != 0x0101 || response.mid(4, 16) != request.mid(4, 16) ||
        field(response, 2) != response.size() - 20 || field(response, 2) % 4 != 0) return {};
    for (qsizetype offset = 20; offset + 4 <= response.size();) {
        const auto type = field(response, offset);
        const auto length = field(response, offset + 2);
        offset += 4;
        if (offset + length > response.size()) return {};
        if (type == 0x0020 && (length == 8 || length == 20) && response[offset] == 0) {
            const auto family = uchar(response[offset + 1]);
            const auto port = field(response, offset + 2) ^ 0x2112;
            if (!port) return {};
            Q_IPV6ADDR raw{};
            if (family == 1 && length == 8) {
                quint32 address = 0;
                for (int i = 0; i < 4; ++i)
                    address = (address << 8) | quint32(uchar(response[offset + 4 + i] ^ request[4 + i]));
                return QHostAddress(address).toString() + ":" + QString::number(port);
            }
            if (family == 2 && length == 20) {
                for (int i = 0; i < 16; ++i) raw.c[i] = uchar(response[offset + 4 + i] ^ request[4 + i]);
                return "[" + QHostAddress(raw).toString() + "]:" + QString::number(port);
            }
        }
        offset += (length + 3) & ~3u;
    }
    return {};
}
}

StunProbe::StunProbe(QObject* parent) : QObject(parent) {
    latencyTimer_.setSingleShot(true);
    latencyTimer_.setTimerType(Qt::PreciseTimer);
    lossTimer_.setSingleShot(true);
    timeout_.setSingleShot(true);
    connect(&latencyTimer_, &QTimer::timeout, this, [this] {
        latencyDue_ = true;
        send();
    });
    connect(&lossTimer_, &QTimer::timeout, this, &StunProbe::send);
    connect(&timeout_, &QTimer::timeout, this, [this] { record(false); });
    connect(&socket_, &QUdpSocket::readyRead, this, &StunProbe::receive);
}
void StunProbe::start(quint16 relayPort, const QString& host, quint16 port) {
    stop();
    if (QHostAddress address(host); address.protocol() == QAbstractSocket::IPv4Protocol) {
        target_ = {1, {}, port};
        const auto ip = address.toIPv4Address();
        for (int shift = 24; shift >= 0; shift -= 8) target_.bytes.push_back(std::byte((ip >> shift) & 255));
    } else if (address.protocol() == QAbstractSocket::IPv6Protocol) {
        target_ = {4, {}, port};
        const auto ip = address.toIPv6Address();
        for (const auto byte : ip.c) target_.bytes.push_back(std::byte(byte));
    } else {
        // Resolve this fixed diagnostics target locally. Device-bound UDP
        // adapters may not support a domain destination in SOCKS datagrams.
        lookupId_ = QHostInfo::lookupHost(host, this, [this, relayPort, port](const QHostInfo& result) {
            if (lookupId_ != result.lookupId()) return;
            lookupId_ = -1;
            const auto addresses = result.addresses();
            const auto ipv4 = std::find_if(addresses.cbegin(), addresses.cend(), [](const QHostAddress& ip) {
                return ip.protocol() == QAbstractSocket::IPv4Protocol;
            });
            if (result.error() != QHostInfo::NoError || addresses.isEmpty()) {
                emit sample({{"status", "unavailable"}});
                return;
            }
            start(relayPort, (ipv4 == addresses.cend() ? addresses.first() : *ipv4).toString(), port);
        });
        return;
    }
    if (!relayPort || !socket_.bind(QHostAddress::LocalHost, quint16(0))) {
        emit sample({{"status", "unavailable"}}); return;
    }
    relayPort_ = relayPort;
    latencyDue_ = true;
    lossMeasuring_ = true;
    send();
}
void StunProbe::stop() {
    if (lookupId_ >= 0) {
        QHostInfo::abortHostLookup(lookupId_);
        lookupId_ = -1;
    }
    latencyTimer_.stop(); lossTimer_.stop(); timeout_.stop(); socket_.close();
    relayPort_ = 0; request_.clear();
    latencyDue_ = false; lossMeasuring_ = false;
    lossCompleted_ = 0; lossMissed_ = 0;
    jitterSamples_ = 0; consecutiveTimeouts_ = 0;
    lastRttMs_ = 0; jitterMs_ = 0; hasLastRtt_ = false;
}
void StunProbe::send() {
    if (!relayPort_ || !request_.isEmpty()) return;
    request_ = QByteArray::fromHex("000100002112a442");
    for (int i = 0; i < 3; ++i) {
        const auto word = QRandomGenerator::system()->generate();
        for (int shift = 24; shift >= 0; shift -= 8) request_.append(char(word >> shift));
    }
    const auto packet = netch::encodeSocksDatagram(target_, bytes(request_));
    elapsed_.start();
    if (!packet || socket_.writeDatagram(reinterpret_cast<const char*>(packet->data()), qsizetype(packet->size()),
                                        QHostAddress::LocalHost, relayPort_) != qsizetype(packet->size())) {
        request_.clear();
        QJsonObject result;
        if (lossMeasuring_) {
            lossMeasuring_ = false;
            result["lossUnavailable"] = true;
        }
        if (latencyDue_) {
            latencyDue_ = false;
            result["status"] = "unavailable";
            latencyTimer_.start(latencyIntervalMs);
        }
        if (!result.isEmpty()) emit sample(result);
        return;
    }
    timeout_.start(2000);
}
void StunProbe::receive() {
    while (socket_.hasPendingDatagrams()) {
        const auto datagram = socket_.receiveDatagram(2048);
        if (request_.isEmpty() || datagram.senderAddress() != QHostAddress::LocalHost || datagram.senderPort() != relayPort_) continue;
        const auto wire = datagram.data();
        const auto decoded = netch::decodeSocksDatagram(bytes(wire));
        if (!decoded.datagram) continue;
        const auto& payload = decoded.datagram->payload;
        const auto mapping = mappedAddress(QByteArray(reinterpret_cast<const char*>(payload.data()), qsizetype(payload.size())), request_);
        if (!mapping.isEmpty()) record(true, mapping);
    }
}
void StunProbe::record(bool success, const QString& mapping) {
    request_.clear(); timeout_.stop();
    QJsonObject result;
    if (lossMeasuring_) {
        ++lossCompleted_;
        if (!success) ++lossMissed_;
        if (lossCompleted_ == lossSampleCount) {
            lossMeasuring_ = false;
            result["completed"] = lossCompleted_;
            result["missed"] = lossMissed_;
        } else {
            const auto delay = qMax(qint64(0), lossSampleIntervalMs - elapsed_.elapsed());
            lossTimer_.start(int(delay));
        }
    }
    if (latencyDue_) {
        latencyDue_ = false;
        result["status"] = success ? "ok" : "timeout";
        if (success) {
            const double rttMs = double(elapsed_.nsecsElapsed()) / 1000000.0;
            consecutiveTimeouts_ = 0;
            if (hasLastRtt_) {
                const double delta = qAbs(rttMs - lastRttMs_);
                jitterMs_ = jitterSamples_ == 0 ? delta : (jitterMs_ + (delta - jitterMs_) / 16.0);
                ++jitterSamples_;
                result["jitterMs"] = jitterMs_;
            } else {
                hasLastRtt_ = true;
            }
            lastRttMs_ = rttMs;
            result["rttMs"] = rttMs;
            result["mapping"] = mapping;
        } else {
            ++consecutiveTimeouts_;
        }
        result["consecutiveTimeouts"] = consecutiveTimeouts_;
        latencyTimer_.start(latencyIntervalMs);
    }
    if (!result.isEmpty()) emit sample(result);
}
