#include "netch/SocksDatagram.hpp"
#include <array>
#include <algorithm>

namespace netch {
namespace {
std::size_t addressSize(std::uint8_t type) { return type == 1 ? 4 : type == 4 ? 16 : 0; }
unsigned u(std::byte value) { return std::to_integer<unsigned>(value); }
}
std::optional<std::size_t> encodeSocksHeader(const SocksAddress& address, std::span<std::byte> output) {
    const bool domain = address.type == 3;
    if (address.port == 0 || (domain && (address.bytes.empty() || address.bytes.size() > 255)) ||
        (!domain && (addressSize(address.type) == 0 || address.bytes.size() != addressSize(address.type)))) return {};
    const auto header = 6 + address.bytes.size() + (domain ? 1 : 0);
    if (output.size() < header) return {};
    output[0] = output[1] = output[2] = std::byte{0}; output[3] = std::byte{address.type};
    std::size_t offset = 4;
    if (domain) output[offset++] = std::byte(address.bytes.size());
    std::copy(address.bytes.begin(), address.bytes.end(), output.begin() + offset); offset += address.bytes.size();
    output[offset++] = std::byte(address.port >> 8); output[offset] = std::byte(address.port & 255);
    return header;
}
std::optional<std::vector<std::byte>> encodeSocksDatagram(const SocksAddress& address, std::span<const std::byte> payload) {
    std::array<std::byte, 262> output;
    const auto length = encodeSocksHeader(address, output);
    if (!length) return {};
    const auto header = *length;
    if (header + payload.size() > 65507) return {};
    std::vector<std::byte> packet;
    packet.reserve(header + payload.size());
    packet.insert(packet.end(), output.begin(), output.begin() + header);
    packet.insert(packet.end(), payload.begin(), payload.end());
    return packet;
}
DecodeResult decodeSocksDatagram(std::span<const std::byte> packet) {
    if (packet.size() > 65527) return {{}, DatagramError::TooLarge};
    if (packet.size() < 4) return {{}, DatagramError::Truncated};
    if (packet[0] != std::byte{0} || packet[1] != std::byte{0}) return {{}, DatagramError::Reserved};
    if (packet[2] != std::byte{0}) return {{}, DatagramError::FragmentUnsupported};
    const auto type = static_cast<std::uint8_t>(u(packet[3]));
    std::size_t offset = 4, count = addressSize(type);
    if (type == 3) {
        if (packet.size() < 5) return {{}, DatagramError::Truncated};
        count = u(packet[offset++]);
    }
    if (count == 0) return {{}, DatagramError::Address};
    if (packet.size() < offset + count + 2) return {{}, DatagramError::Truncated};
    SocksAddress target{type, {packet.begin() + offset, packet.begin() + offset + count}, 0};
    offset += count;
    target.port = static_cast<std::uint16_t>((u(packet[offset]) << 8) | u(packet[offset + 1]));
    if (!target.port) return {{}, DatagramError::Address};
    return {DecodedDatagram{std::move(target), packet.subspan(offset + 2)}, DatagramError::None};
}
}
