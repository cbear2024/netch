#pragma once
#include "Socks5Udp.hpp"
#include "SessionTable.hpp"
#include <chrono>

namespace netch {
struct UdpForwarderConfig {
    Socks5UdpConfig socks;
    Endpoint dns{"1.1.1.1", 53};
    bool proxyDns{true};
    std::size_t maxEndpoints{4096}, maxConnections{256}, maxPackets{512}, maxDnsQueries{512};
    std::chrono::milliseconds idleTimeout{600000}, retryCooldown{300}, dnsTimeout{5000};
    bool prioritizeGameUdp{};
};
struct UdpForwarderStats {
    std::uint64_t accepted{}, dropped{}, invalid{}, sentBytes{}, receivedBytes{}, failures{};
    std::uint64_t prioritySent{};
};
enum class UdpAdmission { Bypass, Queued, Dropped };
// Driver-independent bridge. The driver owns classification; this class owns
// generations, copied packets/options, sockets, DNS correlation and shutdown.
class UdpForwarder {
public:
    static constexpr std::size_t MaxOptions = 4105;
    using Sink = std::function<bool(std::uint64_t, const Endpoint&, std::span<const std::byte>, std::span<const std::byte>)>;
    using Sent = std::function<void(std::size_t)>;
    using Factory = std::function<std::shared_ptr<IDatagramTransport>(boost::asio::io_context&, const SessionKey&, IDatagramTransport::Receive, Socks5Udp::Status)>;
    UdpForwarder(UdpForwarderConfig, Sink, Sent = {}, Factory = {});
    ~UdpForwarder();
    UdpForwarder(const UdpForwarder&) = delete;
    UdpForwarder& operator=(const UdpForwarder&) = delete;
    bool open(std::uint64_t id, bool proxyGame, bool redirectDns, Endpoint local = {});
    void close(std::uint64_t id);
    UdpAdmission submit(std::uint64_t id, Endpoint, std::span<const std::byte> payload, std::span<const std::byte> options);
    // Control thread only. Closes the sink barrier, cancels I/O and joins the
    // executor before returning. No injection callback can follow this return.
    void stop();
    UdpForwarderStats stats() const;
private:
    struct State;
    std::unique_ptr<State> state_;
};
}
