#pragma once
#include <cstddef>
#include <span>

namespace netch {
// Only structurally valid DNS queries enter the optional DNS redirector.
// Arbitrary game datagrams on UDP/53 must remain opaque UDP traffic.
inline bool isDnsQuery(std::span<const std::byte> bytes) {
    const auto value = [&](std::size_t n) { return std::to_integer<unsigned>(bytes[n]); };
    if (bytes.size() < 12 || (value(2) & 0xf8) != 0) return false;
    const auto questions = (value(4) << 8) | value(5);
    if (!questions || questions > 128) return false;
    std::size_t offset = 12;
    for (unsigned question = 0; question < questions; ++question) {
        std::size_t nameLength = 0;
        for (;;) {
            if (offset >= bytes.size()) return false;
            const auto length = value(offset++);
            if (!length) break;
            if ((length & 0xc0) == 0xc0) {
                if (offset >= bytes.size()) return false;
                const auto pointer = ((length & 63) << 8) | value(offset++);
                if (pointer < 12 || pointer >= offset - 2) return false;
                break;
            }
            if (length > 63 || offset + length > bytes.size()) return false;
            nameLength += length + 1;
            if (nameLength > 254) return false;
            offset += length;
        }
        if (offset + 4 > bytes.size()) return false;
        if ((value(offset) | value(offset + 1)) == 0 || (value(offset + 2) | value(offset + 3)) == 0) return false;
        offset += 4;
    }
    return true;
}
}
