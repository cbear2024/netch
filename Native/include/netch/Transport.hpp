#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <system_error>
#include <vector>

namespace netch {
struct Endpoint {
    std::string address;
    std::uint16_t port{};
    bool operator==(const Endpoint&) const = default;
};
using Completion = std::function<void(std::error_code)>;
// All callbacks execute on the adapter executor, never a driver callback thread.
// Callbacks must not throw; lifecycle stop/drain belongs to the control thread.
// Admission is bounded; false means the caller retains the packet and must drop/count it.
class IDatagramTransport {
public:
    using Receive = std::function<void(Endpoint, std::span<const std::byte>)>;
    virtual ~IDatagramTransport() = default;
    virtual bool trySend(Endpoint, std::shared_ptr<const std::vector<std::byte>>, Completion) = 0;
    virtual void stop(Completion) = 0;
};
class IStreamTransport {
public:
    virtual ~IStreamTransport() = default;
    virtual void connect(Endpoint, Completion) = 0;
    virtual void close() = 0;
};
// IP packet semantics, independent of SOCKS: preserves IPv4/IPv6 packet boundaries.
// Wintun/WireGuard/OpenVPN/MASQUE adapters must implement this plane explicitly.
class IIpTunnel {
public:
    virtual ~IIpTunnel() = default;
    virtual std::size_t mtu() const noexcept = 0;
    virtual bool tryWrite(std::span<const std::byte> packet) = 0;
    virtual void stop(Completion) = 0;
};
}
