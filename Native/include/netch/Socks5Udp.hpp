#pragma once
#include "Transport.hpp"
#include <boost/asio/io_context.hpp>
#include <chrono>

namespace netch {
struct Socks5UdpConfig {
    Endpoint proxy;
    std::string username, password;
    std::chrono::milliseconds handshakeTimeout{4000};
    std::size_t maxPending{64}, maxPendingBytes{1024 * 1024};
};
// At most two asynchronous associations (one per destination address family),
// sharing one admission budget. This works with SOCKS backends that choose an
// IPv4/IPv6 outbound socket from the first destination. No per-session threads.
// Both associations share a strand, including receive and status callbacks.
// A failed instance is terminal; the owner may recreate it after its cooldown.
class Socks5Udp final : public IDatagramTransport {
public:
    using Status = std::function<void(std::error_code)>; // {} ready, otherwise failed
    static std::shared_ptr<Socks5Udp> create(boost::asio::io_context&, Socks5UdpConfig, Receive, Status = {});
    ~Socks5Udp() override;
    bool trySend(Endpoint, std::shared_ptr<const std::vector<std::byte>>, Completion) override;
    void stop(Completion) override;
private:
    struct State;
    struct Group;
    explicit Socks5Udp(std::shared_ptr<Group> state) : state_(std::move(state)) {}
    std::shared_ptr<Group> state_;
};
}
