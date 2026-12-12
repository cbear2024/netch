#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace netch {
enum class Protocol { Direct, Socks5, Tuic5, Hysteria1, Hysteria2, Shadowsocks,
    Shadowsocks2022, ShadowsocksR, WireGuard, Vless, Vmess, Trojan, AnyTls,
    OpenVpn, Kcp, Masque, Http, Naive };
enum class Plane : std::uint8_t { None = 0, Stream = 1, Datagram = 2, IpTunnel = 4 };
constexpr Plane operator|(Plane a, Plane b) { return Plane(std::uint8_t(a) | std::uint8_t(b)); }
constexpr bool contains(Plane available, Plane required) {
    return (std::uint8_t(available) & std::uint8_t(required)) == std::uint8_t(required);
}
enum class Backend { Native, SingBox, Independent };
struct ProtocolDescriptor {
    Protocol id;
    std::string_view name;
    std::string_view configType;
    Backend backend;
    Plane planes; // Protocol semantics; availability still requires executable/config checks.
    bool profileImplemented;
};
std::span<const ProtocolDescriptor> protocols();
const ProtocolDescriptor& describe(Protocol protocol);
const ProtocolDescriptor* findProtocol(std::string_view name);
struct Selection {
    const ProtocolDescriptor* descriptor{};
    std::string error;
    explicit operator bool() const { return descriptor != nullptr && error.empty(); }
};
Selection selectProtocol(Protocol protocol, Plane required);
}
