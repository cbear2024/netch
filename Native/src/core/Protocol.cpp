#include "netch/Protocol.hpp"
#include <array>
#include <stdexcept>

namespace netch {
namespace {
constexpr auto both = Plane::Stream | Plane::Datagram;
constexpr std::array entries{
    ProtocolDescriptor{Protocol::Direct, "Direct TCP / UDP", "direct", Backend::SingBox, both, true},
    ProtocolDescriptor{Protocol::Socks5, "SOCKS5 UDP Associate", "socks", Backend::SingBox, both, true},
    ProtocolDescriptor{Protocol::Tuic5, "TUIC v5", "tuic", Backend::SingBox, both, true},
    ProtocolDescriptor{Protocol::Hysteria1, "Hysteria 1", "hysteria", Backend::SingBox, both, true},
    ProtocolDescriptor{Protocol::Hysteria2, "Hysteria 2", "hysteria2", Backend::SingBox, both, true},
    ProtocolDescriptor{Protocol::Shadowsocks, "Shadowsocks", "shadowsocks", Backend::SingBox, both, true},
    ProtocolDescriptor{Protocol::Shadowsocks2022, "Shadowsocks 2022", "shadowsocks2022", Backend::SingBox, both, true},
    ProtocolDescriptor{Protocol::ShadowsocksR, "ShadowsocksR", "ssr", Backend::Independent, both, false},
    ProtocolDescriptor{Protocol::WireGuard, "WireGuard", "wireguard", Backend::Independent, both | Plane::IpTunnel, false},
    ProtocolDescriptor{Protocol::Vless, "VLESS / Reality / XUDP", "vless", Backend::SingBox, both, true},
    ProtocolDescriptor{Protocol::Vmess, "VMess", "vmess", Backend::SingBox, both, true},
    ProtocolDescriptor{Protocol::Trojan, "Trojan", "trojan", Backend::SingBox, both, true},
    ProtocolDescriptor{Protocol::AnyTls, "AnyTLS", "anytls", Backend::SingBox, both, true},
    ProtocolDescriptor{Protocol::OpenVpn, "OpenVPN", "openvpn", Backend::Independent, both | Plane::IpTunnel, false},
    ProtocolDescriptor{Protocol::Kcp, "KCP", "kcp", Backend::Independent, both, false},
    ProtocolDescriptor{Protocol::Masque, "MASQUE", "masque", Backend::Independent, Plane::Datagram | Plane::IpTunnel, false},
    ProtocolDescriptor{Protocol::Http, "HTTP (legacy)", "http", Backend::SingBox, Plane::Stream, true},
    ProtocolDescriptor{Protocol::Naive, "NaiveProxy (legacy)", "naive", Backend::SingBox, Plane::Stream, true}
};
}
std::span<const ProtocolDescriptor> protocols() { return entries; }
const ProtocolDescriptor& describe(Protocol protocol) {
    for (const auto& entry : entries) if (entry.id == protocol) return entry;
    throw std::invalid_argument("Unknown protocol");
}
const ProtocolDescriptor* findProtocol(std::string_view name) {
    for (const auto& entry : entries) if (entry.configType == name) return &entry;
    return nullptr;
}
Selection selectProtocol(Protocol protocol, Plane required) {
    const auto& entry = describe(protocol);
    if (!entry.profileImplemented) return {nullptr, "Independent adapter is not implemented"};
    if (!contains(entry.planes, required)) return {nullptr, "Adapter does not provide the required data plane"};
    return {&entry, {}};
}
}
