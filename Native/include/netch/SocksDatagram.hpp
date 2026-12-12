#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace netch {
// RFC 1928 codec only. No game payload inspection or application protocol whitelist.
struct SocksAddress {
    std::uint8_t type{1}; // 1 IPv4, 3 domain (wire bytes without length), 4 IPv6
    std::vector<std::byte> bytes;
    std::uint16_t port{};
    bool operator==(const SocksAddress&) const = default;
};
enum class DatagramError { None, Truncated, Reserved, FragmentUnsupported, Address, TooLarge };
struct DecodedDatagram {
    SocksAddress target;
    std::span<const std::byte> payload;
};
struct DecodeResult {
    std::optional<DecodedDatagram> datagram;
    DatagramError error{DatagramError::None};
};
std::optional<std::vector<std::byte>> encodeSocksDatagram(const SocksAddress&, std::span<const std::byte>);
DecodeResult decodeSocksDatagram(std::span<const std::byte>);
std::optional<std::size_t> encodeSocksHeader(const SocksAddress&, std::span<std::byte> output);
}
