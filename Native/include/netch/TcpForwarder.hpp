#pragma once
#include "Socks5Udp.hpp"
#include <cstdint>

namespace netch {
struct TcpForwarderConfig {
    Socks5UdpConfig socks;
    std::size_t maxConnections{1024};
    std::size_t maxRoutes{4096};
    std::uint32_t halfCloseTimeoutMs{45000};
    std::uint32_t keepAliveTimeMs{30000};
    std::uint32_t keepAliveIntervalMs{10000};
};
// Loopback TCP ingress for Netch's existing connect-redirection ABI. Native
// SOCKS CONNECT is an adapter detail, independent of the driver's rule matcher.
class TcpForwarder {
public:
    using Traffic = std::function<void(std::size_t, bool upload)>;
    explicit TcpForwarder(TcpForwarderConfig, Traffic = {});
    explicit TcpForwarder(Socks5UdpConfig, Traffic = {}, std::size_t maxConnections = 1024, std::size_t maxRoutes = 4096);
    ~TcpForwarder();
    TcpForwarder(const TcpForwarder&) = delete;
    TcpForwarder& operator=(const TcpForwarder&) = delete;
    std::uint16_t port() const;
    bool map(std::uint64_t endpointId, bool ipv6, std::uint16_t localPort, Endpoint target);
    void unmap(std::uint64_t endpointId);
    void stop();
private:
    struct State;
    std::unique_ptr<State> state_;
};
}
