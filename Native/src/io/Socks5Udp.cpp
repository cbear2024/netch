#include "netch/Socks5Udp.hpp"
#include "netch/SocksDatagram.hpp"
#include "AsyncResolver.hpp"
#include <boost/asio.hpp>
#ifdef _WIN32
#include <mstcpip.h>
#include <mswsock.h>
#endif
#include <array>
#include <atomic>
#include <deque>
#include <mutex>

namespace netch {
namespace asio = boost::asio;
using asio::ip::tcp;
using asio::ip::udp;
namespace {
std::error_code standard(const boost::system::error_code& error) {
    if (error == asio::error::operation_aborted) return std::make_error_code(std::errc::operation_canceled);
    return static_cast<std::error_code>(error);
}
bool isConnectionReset(const boost::system::error_code& error) {
    if (error == asio::error::connection_reset) return true;
#ifdef _WIN32
    if (error == boost::system::error_code(WSAECONNRESET, boost::system::system_category())) return true;
#endif
    return false;
}
void enableControlKeepAlive(tcp::socket& socket) {
    boost::system::error_code ignored;
    socket.set_option(asio::socket_base::keep_alive(true), ignored);
#ifdef _WIN32
    tcp_keepalive ka{};
    ka.onoff = 1;
    ka.keepalivetime = 30000;
    ka.keepaliveinterval = 10000;
    DWORD bytesReturned = 0;
    WSAIoctl(socket.native_handle(), SIO_KEEPALIVE_VALS, &ka, sizeof(ka),
        nullptr, 0, &bytesReturned, nullptr, nullptr);
#endif
}
SocksAddress wireAddress(const Endpoint& endpoint) {
    boost::system::error_code error;
    const auto address = asio::ip::make_address(endpoint.address, error);
    SocksAddress result;
    result.port = endpoint.port;
    if (error) {
        if (endpoint.address.empty() || endpoint.address.size() > 253 || endpoint.address.find('\0') != std::string::npos)
            throw std::invalid_argument("Invalid SOCKS destination");
        result.type = 3;
        for (const auto byte : endpoint.address) result.bytes.push_back(std::byte(static_cast<unsigned char>(byte)));
    } else if (address.is_v4()) {
        if (address.is_multicast() || address.is_unspecified() || address.to_v4().to_uint() == 0xffffffff)
            throw std::invalid_argument("UDP destination must be unicast");
        result.type = 1;
        for (const auto byte : address.to_v4().to_bytes()) result.bytes.push_back(std::byte(byte));
    } else {
        if (address.is_multicast() || address.is_unspecified()) throw std::invalid_argument("UDP destination must be unicast");
        result.type = 4;
        for (const auto byte : address.to_v6().to_bytes()) result.bytes.push_back(std::byte(byte));
    }
    return result;
}
std::optional<Endpoint> numericAddress(const SocksAddress& wire) {
    if (wire.type == 1) {
        asio::ip::address_v4::bytes_type bytes;
        for (std::size_t i = 0; i < bytes.size(); ++i) bytes[i] = std::to_integer<unsigned char>(wire.bytes[i]);
        return Endpoint{asio::ip::address_v4(bytes).to_string(), wire.port};
    }
    if (wire.type == 4) {
        asio::ip::address_v6::bytes_type bytes;
        for (std::size_t i = 0; i < bytes.size(); ++i) bytes[i] = std::to_integer<unsigned char>(wire.bytes[i]);
        return Endpoint{asio::ip::address_v6(bytes).to_string(), wire.port};
    }
    return {};
}
}
struct Socks5Udp::State : std::enable_shared_from_this<State> {
    struct Pending {
        SocksAddress target;
        std::shared_ptr<const std::vector<std::byte>> bytes;
        Completion complete;
    };
    asio::strand<asio::io_context::executor_type> strand;
    tcp::socket control;
    udp::socket socket;
    detail::AsyncResolver resolver;
    asio::steady_timer deadline;
    Socks5UdpConfig config;
    Receive receive;
    Status status;
    std::deque<Pending> queue;
    std::vector<Completion> stopCallbacks;
    std::atomic<std::size_t> pending{}, pendingBytes{};
    std::atomic<bool> stopping{};
    std::size_t tasks{};
    bool ready{}, sending{}, failureReported{};

    State(asio::strand<asio::io_context::executor_type> executor, Socks5UdpConfig value, Receive incoming, Status event)
        : strand(std::move(executor)), control(strand), socket(strand), resolver(strand), deadline(strand),
          config(std::move(value)), receive(std::move(incoming)), status(std::move(event)) {}
    void spawn(asio::awaitable<void> work) {
        ++tasks;
        asio::co_spawn(strand, std::move(work), [self = shared_from_this()](std::exception_ptr exception) {
            if (exception && !self->stopping) {
                try { std::rethrow_exception(exception); }
                catch (const boost::system::system_error& error) { self->fail(standard(error.code())); }
                catch (...) { self->fail(std::make_error_code(std::errc::protocol_error)); }
            }
            --self->tasks;
            self->finishStop();
        });
    }
    void start() {
        if (stopping) { finishStop(); return; }
        deadline.expires_after(config.handshakeTimeout);
        deadline.async_wait([self = shared_from_this()](boost::system::error_code error) {
            if (!error && !self->ready && !self->stopping) self->fail(std::make_error_code(std::errc::timed_out));
        });
        spawn(negotiate());
    }
    asio::awaitable<void> negotiate() {
        const auto addresses = co_await resolver.resolve(config.proxy.address, config.proxy.port);
        co_await asio::async_connect(control, addresses, asio::use_awaitable);
        control.set_option(tcp::no_delay(true));
        enableControlKeepAlive(control);
        const std::array<unsigned char, 3> hello{5, 1, static_cast<unsigned char>(config.username.empty() && config.password.empty() ? 0 : 2)};
        std::array<unsigned char, 2> answer{};
        co_await asio::async_write(control, asio::buffer(hello), asio::use_awaitable);
        co_await asio::async_read(control, asio::buffer(answer), asio::use_awaitable);
        if (answer[0] != 5 || answer[1] != hello[2]) throw std::runtime_error("SOCKS method rejected");
        if (hello[2] == 2) {
            std::vector<unsigned char> auth{1, static_cast<unsigned char>(config.username.size())};
            auth.insert(auth.end(), config.username.begin(), config.username.end());
            auth.push_back(static_cast<unsigned char>(config.password.size()));
            auth.insert(auth.end(), config.password.begin(), config.password.end());
            co_await asio::async_write(control, asio::buffer(auth), asio::use_awaitable);
            co_await asio::async_read(control, asio::buffer(answer), asio::use_awaitable);
            if (answer[0] != 1 || answer[1] != 0) throw std::runtime_error("SOCKS authentication rejected");
        }
        const std::array<unsigned char, 10> associate{5, 3, 0, 1, 0, 0, 0, 0, 0, 0};
        co_await asio::async_write(control, asio::buffer(associate), asio::use_awaitable);
        std::array<unsigned char, 4> header{};
        co_await asio::async_read(control, asio::buffer(header), asio::use_awaitable);
        if (header[0] != 5 || header[1] != 0 || header[2] != 0) throw std::runtime_error("SOCKS UDP Associate rejected");
        std::vector<unsigned char> raw;
        if (header[3] == 1) raw.resize(4);
        else if (header[3] == 4) raw.resize(16);
        else if (header[3] == 3) {
            std::array<unsigned char, 1> length{};
            co_await asio::async_read(control, asio::buffer(length), asio::use_awaitable);
            if (!length[0]) throw std::runtime_error("Empty SOCKS relay domain");
            raw.resize(length[0]);
        } else throw std::runtime_error("Invalid SOCKS relay address");
        co_await asio::async_read(control, asio::buffer(raw), asio::use_awaitable);
        co_await asio::async_read(control, asio::buffer(answer), asio::use_awaitable);
        const auto port = static_cast<std::uint16_t>((answer[0] << 8) | answer[1]);
        if (!port) throw std::runtime_error("Invalid SOCKS relay port");
        asio::ip::address relay;
        if (header[3] == 1) {
            asio::ip::address_v4::bytes_type bytes;
            std::copy(raw.begin(), raw.end(), bytes.begin()); relay = asio::ip::address_v4(bytes);
        } else if (header[3] == 4) {
            asio::ip::address_v6::bytes_type bytes;
            std::copy(raw.begin(), raw.end(), bytes.begin()); relay = asio::ip::address_v6(bytes);
        } else {
            const std::string domain(raw.begin(), raw.end());
            if (domain.find('\0') != std::string::npos) throw std::runtime_error("Invalid SOCKS relay domain");
            const auto resolved = co_await resolver.resolve(domain, port);
            if (resolved.empty()) throw std::runtime_error("SOCKS relay DNS failed");
            relay = resolved.front().address();
            for (const auto& item : resolved)
                if (item.address().is_v6() == control.remote_endpoint().address().is_v6()) { relay = item.address(); break; }
        }
        if (relay.is_unspecified()) relay = control.remote_endpoint().address();
        if (relay.is_multicast()) throw std::runtime_error("SOCKS relay is not unicast");
        const udp::endpoint remote(relay, port);
        socket.open(remote.protocol());
#ifdef _WIN32
        {
            BOOL newBehavior = FALSE;
            DWORD bytesReturned = 0;
            WSAIoctl(socket.native_handle(), SIO_UDP_CONNRESET, &newBehavior, sizeof(newBehavior),
                nullptr, 0, &bytesReturned, nullptr, nullptr);
        }
#endif
        if (relay.is_v6()) socket.set_option(asio::ip::v6_only(true));
        socket.bind(udp::endpoint(remote.protocol(), 0));
        socket.set_option(asio::socket_base::receive_buffer_size(1024 * 1024));
        socket.set_option(asio::socket_base::send_buffer_size(1024 * 1024));
        co_await socket.async_connect(remote, asio::use_awaitable);
        if (stopping) co_return;
        ready = true; deadline.cancel();
        if (status) status({});
        if (stopping) co_return;
        spawn(monitorControl());
        spawn(receivePackets());
        if (!queue.empty() && !sending) { sending = true; spawn(sendPackets()); }
    }
    asio::awaitable<void> monitorControl() {
        std::array<std::byte, 1> byte;
        boost::system::error_code error;
        co_await control.async_read_some(asio::buffer(byte), asio::redirect_error(asio::use_awaitable, error));
        if (!stopping) fail(error ? standard(error) : std::make_error_code(std::errc::protocol_error));
    }
    asio::awaitable<void> receivePackets() {
        std::vector<std::byte> buffer(65536);
        while (!stopping) {
            boost::system::error_code error;
            const auto count = co_await socket.async_receive(asio::buffer(buffer), asio::redirect_error(asio::use_awaitable, error));
            if (stopping) break;
            if (error == asio::error::message_size || isConnectionReset(error)) continue;
            if (error) { fail(standard(error)); break; }
            const auto decoded = decodeSocksDatagram(std::span(buffer).first(count));
            if (!decoded.datagram) continue; // FRAG/truncated/invalid envelopes never reach a game.
            const auto source = numericAddress(decoded.datagram->target);
            if (source && receive) receive(*source, decoded.datagram->payload);
        }
    }
    asio::awaitable<void> sendPackets() {
        struct PumpGuard {
            State& owner;
            ~PumpGuard() { owner.sending = false; if (owner.stopping) owner.drain(); }
        } guard{*this};
        while (!queue.empty() && !stopping) {
            const auto& item = queue.front();
            std::array<std::byte, 262> header;
            const auto length = encodeSocksHeader(item.target, header);
            const bool valid = length && *length + item.bytes->size() <= 65507;
            boost::system::error_code error;
            if (valid) {
                // One UDP datagram from two buffers. Keep the pooled game
                // payload alive through completion without a second full copy.
                const std::array<asio::const_buffer, 2> buffers{asio::buffer(header.data(), *length), asio::buffer(*item.bytes)};
                co_await socket.async_send(buffers, asio::redirect_error(asio::use_awaitable, error));
                if (isConnectionReset(error)) error.clear();
            }
            auto finished = std::move(queue.front()); queue.pop_front();
            release(finished, valid ? standard(error) : std::make_error_code(std::errc::message_size));
            if (error && !stopping) fail(standard(error));
        }
    }
    void release(const Pending& item, std::error_code error) {
        pendingBytes -= item.bytes->size(); --pending;
        if (item.complete) item.complete(error);
    }
    void drain() {
        if (sending) return;
        while (!queue.empty()) {
            auto item = std::move(queue.front()); queue.pop_front();
            release(item, std::make_error_code(std::errc::operation_canceled));
        }
    }
    void cancel() {
        ready = false;
        boost::system::error_code ignored;
        resolver.cancel(); deadline.cancel(); control.close(ignored); socket.close(ignored);
        drain();
    }
    void fail(std::error_code error) {
        if (stopping.exchange(true)) return;
        cancel();
        if (!failureReported && status) { failureReported = true; status(error); }
        finishStop();
    }
    void stop(Completion complete) {
        stopping = true;
        asio::post(strand, [self = shared_from_this(), complete = std::move(complete)]() mutable {
            if (complete) self->stopCallbacks.push_back(std::move(complete));
            self->cancel(); self->finishStop();
        });
    }
    void finishStop() {
        if (!stopping || tasks || pending != 0) return;
        auto callbacks = std::move(stopCallbacks);
        for (auto& callback : callbacks) callback({});
    }
    bool trySend(Endpoint target, std::shared_ptr<const std::vector<std::byte>> bytes, Completion complete) {
        if (!bytes || !target.port || bytes->size() > 65507 || stopping) return false;
        SocksAddress destination;
        try { destination = wireAddress(target); } catch (...) { return false; }
        auto count = pending.load();
        do { if (count >= config.maxPending) return false; } while (!pending.compare_exchange_weak(count, count + 1));
        const auto size = bytes->size();
        auto used = pendingBytes.load();
        do {
            if (size > config.maxPendingBytes || used > config.maxPendingBytes - size) { --pending; return false; }
        } while (!pendingBytes.compare_exchange_weak(used, used + size));
        try {
            asio::post(strand, [self = shared_from_this(), item = Pending{std::move(destination), std::move(bytes), std::move(complete)}]() mutable {
                if (self->stopping) { self->release(item, std::make_error_code(std::errc::operation_canceled)); self->finishStop(); return; }
                self->queue.push_back(std::move(item));
                if (self->ready && !self->sending) { self->sending = true; self->spawn(self->sendPackets()); }
            });
        } catch (...) { pendingBytes -= size; --pending; return false; }
        return true;
    }
};
struct Socks5Udp::Group : std::enable_shared_from_this<Group> {
    asio::io_context& io;
    asio::strand<asio::io_context::executor_type> strand;
    Socks5UdpConfig config;
    Receive receive;
    Status status;
    std::mutex mutex;
    std::array<std::shared_ptr<State>, 2> associations;
    std::array<bool, 2> familyFailed{};
    std::atomic<std::size_t> pending{}, bytesPending{};
    std::atomic<bool> stopping{}, readyReported{}, failureReported{};
    Group(asio::io_context& context, Socks5UdpConfig value, Receive incoming, Status event)
        : io(context), strand(asio::make_strand(context)), config(std::move(value)), receive(std::move(incoming)), status(std::move(event)) {}
    void notify(std::size_t index, std::error_code error) {
        if (error) {
            bool notifyFailure = false;
            {
                std::lock_guard lock(mutex);
                if (stopping) return;
                associations[index].reset();
                familyFailed[index] = true;
                notifyFailure = !associations[0] && !associations[1];
            }
            if (notifyFailure && !failureReported.exchange(true)) {
                stop({});
                if (status) status(error);
            }
        } else if (!stopping && !readyReported.exchange(true) && status) status({});
    }
    bool trySend(Endpoint target, std::shared_ptr<const std::vector<std::byte>> bytes, Completion complete) {
        if (!bytes || stopping) return false;
        auto count = pending.load();
        do { if (count >= config.maxPending) return false; } while (!pending.compare_exchange_weak(count, count + 1));
        const auto size = bytes->size();
        auto used = bytesPending.load();
        do {
            if (size > config.maxPendingBytes || used > config.maxPendingBytes - size) { --pending; return false; }
        } while (!bytesPending.compare_exchange_weak(used, used + size));
        bool accepted = false;
        try {
            std::lock_guard lock(mutex);
            if (!stopping) {
                boost::system::error_code error;
                const auto address = asio::ip::make_address(target.address, error);
                const std::size_t index = !error && address.is_v6() ? 1 : 0;
                if (!familyFailed[index]) {
                    auto& association = associations[index];
                    if (!association) {
                        const auto weak = weak_from_this();
                        association = std::make_shared<State>(strand, config,
                            [weak](Endpoint peer, std::span<const std::byte> payload) {
                                if (const auto group = weak.lock(); group && !group->stopping && group->receive) group->receive(std::move(peer), payload);
                            }, [weak, index](std::error_code result) { if (const auto group = weak.lock()) group->notify(index, result); });
                        asio::post(association->strand, [state = association] { state->start(); });
                    }
                    accepted = association->trySend(std::move(target), std::move(bytes),
                        [weak = weak_from_this(), size, complete = std::move(complete)](std::error_code result) {
                            if (const auto self = weak.lock()) { self->bytesPending -= size; --self->pending; }
                            if (complete) complete(result);
                        });
                }
            }
        } catch (...) { accepted = false; }
        if (!accepted) { bytesPending -= size; --pending; }
        return accepted;
    }
    void stop(Completion complete) {
        stopping = true;
        std::array<std::shared_ptr<State>, 2> copy;
        { std::lock_guard lock(mutex); copy = associations; }
        std::size_t count = 0; for (const auto& association : copy) if (association) ++count;
        if (!count) { if (complete) asio::post(io, [complete = std::move(complete)] { complete({}); }); return; }
        auto remaining = std::make_shared<std::atomic<std::size_t>>(count);
        auto done = std::make_shared<Completion>(std::move(complete));
        for (const auto& association : copy) if (association) association->stop(
            [self = shared_from_this(), remaining, done](std::error_code) { if (--*remaining == 0 && *done) (*done)({}); });
    }
};
std::shared_ptr<Socks5Udp> Socks5Udp::create(asio::io_context& io, Socks5UdpConfig config, Receive receive, Status status) {
    if (config.proxy.address.empty() || !config.proxy.port || config.username.size() > 255 || config.password.size() > 255 ||
        config.handshakeTimeout <= std::chrono::milliseconds::zero()) throw std::invalid_argument("Invalid SOCKS configuration");
    auto state = std::make_shared<Group>(io, std::move(config), std::move(receive), std::move(status));
    return std::shared_ptr<Socks5Udp>(new Socks5Udp(std::move(state)));
}
Socks5Udp::~Socks5Udp() { state_->stop({}); }
bool Socks5Udp::trySend(Endpoint target, std::shared_ptr<const std::vector<std::byte>> bytes, Completion complete) {
    return state_->trySend(std::move(target), std::move(bytes), std::move(complete));
}
void Socks5Udp::stop(Completion complete) { state_->stop(std::move(complete)); }
}
