#pragma once
#include "Transport.hpp"
#include <boost/asio/io_context.hpp>

namespace netch {
// io_context uses IOCP on Windows. Its owner must run the executor through stop
// completion before destroying it. One socket preserves a source port across peers.
class DirectUdp final : public IDatagramTransport {
public:
    ~DirectUdp() override;
    static std::shared_ptr<DirectUdp> bind(boost::asio::io_context&, Endpoint local, Receive,
        std::size_t maxPending = 256, std::size_t maxBytes = 4 * 1024 * 1024);
    Endpoint localEndpoint() const;
    bool trySend(Endpoint, std::shared_ptr<const std::vector<std::byte>>, Completion) override;
    void stop(Completion) override;
private:
    struct State;
    explicit DirectUdp(std::shared_ptr<State> state) : state_(std::move(state)) {}
    std::shared_ptr<State> state_;
};
}
