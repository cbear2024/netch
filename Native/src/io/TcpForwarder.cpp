#include "netch/TcpForwarder.hpp"
#include "AsyncResolver.hpp"
#include <boost/asio.hpp>
#ifdef _WIN32
#include <mstcpip.h>
#endif
#include <array>
#include <atomic>
#include <mutex>
#include <optional>
#include <thread>
#include <unordered_map>

namespace netch {
namespace asio = boost::asio;
using asio::ip::tcp;
namespace {
void enableTcpKeepAlive(tcp::socket& socket, std::uint32_t idleMs, std::uint32_t intervalMs) {
    boost::system::error_code ignored;
    socket.set_option(asio::socket_base::keep_alive(true), ignored);
#ifdef _WIN32
    if (idleMs > 0 && intervalMs > 0) {
        tcp_keepalive ka{};
        ka.onoff = 1;
        ka.keepalivetime = idleMs;
        ka.keepaliveinterval = intervalMs;
        DWORD bytesReturned = 0;
        WSAIoctl(socket.native_handle(), SIO_KEEPALIVE_VALS, &ka, sizeof(ka),
            nullptr, 0, &bytesReturned, nullptr, nullptr);
    }
#else
    (void)idleMs;
    (void)intervalMs;
#endif
}
}
struct TcpForwarder::State {
    struct Route { std::uint64_t id; Endpoint target; };
    struct Connection : std::enable_shared_from_this<Connection> {
        State& owner;
        tcp::socket client, remote;
        detail::AsyncResolver resolver;
        asio::steady_timer deadline;
        asio::steady_timer halfCloseTimer;
        Endpoint target;
        std::uint64_t serial;
        std::size_t tasks{};
        bool closed{}, ready{};
        Connection(State& state, tcp::socket socket, Endpoint peer, std::uint64_t id)
            : owner(state), client(std::move(socket)), remote(state.io), resolver(state.io.get_executor()),
              deadline(state.io), halfCloseTimer(client.get_executor()),
              target(std::move(peer)), serial(id) {}
        void spawn(asio::awaitable<void> work) {
            ++tasks;
            asio::co_spawn(owner.io, std::move(work), [self = shared_from_this()](std::exception_ptr error) {
                if (error) self->close();
                if (--self->tasks == 0) { self->close(); self->owner.active.erase(self->serial); }
            });
        }
        void start() {
            deadline.expires_after(owner.config.socks.handshakeTimeout);
            deadline.async_wait([self = shared_from_this()](boost::system::error_code error) { if (!error && !self->ready) self->close(); });
            spawn(connect());
        }
        asio::awaitable<void> connect() {
            const auto& config = owner.config;
            const auto& socks = config.socks;
            const auto addresses = co_await resolver.resolve(socks.proxy.address, socks.proxy.port);
            co_await asio::async_connect(remote, addresses, asio::use_awaitable);
            remote.set_option(tcp::no_delay(true)); client.set_option(tcp::no_delay(true));
            enableTcpKeepAlive(remote, config.keepAliveTimeMs, config.keepAliveIntervalMs);
            enableTcpKeepAlive(client, config.keepAliveTimeMs, config.keepAliveIntervalMs);
            const std::array<unsigned char, 3> hello{5, 1, static_cast<unsigned char>(socks.username.empty() && socks.password.empty() ? 0 : 2)};
            std::array<unsigned char, 2> answer{};
            co_await asio::async_write(remote, asio::buffer(hello), asio::use_awaitable);
            co_await asio::async_read(remote, asio::buffer(answer), asio::use_awaitable);
            if (answer[0] != 5 || answer[1] != hello[2]) throw std::runtime_error("SOCKS method rejected");
            if (hello[2] == 2) {
                std::vector<unsigned char> auth{1, static_cast<unsigned char>(socks.username.size())};
                auth.insert(auth.end(), socks.username.begin(), socks.username.end()); auth.push_back(static_cast<unsigned char>(socks.password.size()));
                auth.insert(auth.end(), socks.password.begin(), socks.password.end());
                co_await asio::async_write(remote, asio::buffer(auth), asio::use_awaitable);
                co_await asio::async_read(remote, asio::buffer(answer), asio::use_awaitable);
                if (answer[0] != 1 || answer[1] != 0) throw std::runtime_error("SOCKS authentication rejected");
            }
            const auto ip = asio::ip::make_address(target.address);
            std::vector<unsigned char> request{5, 1, 0, static_cast<unsigned char>(ip.is_v4() ? 1 : 4)};
            if (ip.is_v4()) { const auto bytes = ip.to_v4().to_bytes(); request.insert(request.end(), bytes.begin(), bytes.end()); }
            else { const auto bytes = ip.to_v6().to_bytes(); request.insert(request.end(), bytes.begin(), bytes.end()); }
            request.push_back(static_cast<unsigned char>(target.port >> 8)); request.push_back(static_cast<unsigned char>(target.port & 255));
            co_await asio::async_write(remote, asio::buffer(request), asio::use_awaitable);
            std::array<unsigned char, 4> header{};
            co_await asio::async_read(remote, asio::buffer(header), asio::use_awaitable);
            if (header[0] != 5 || header[1] != 0 || header[2] != 0) throw std::runtime_error("SOCKS CONNECT rejected");
            std::size_t count = header[3] == 1 ? 4 : header[3] == 4 ? 16 : 0;
            if (header[3] == 3) {
                std::array<unsigned char, 1> length{};
                co_await asio::async_read(remote, asio::buffer(length), asio::use_awaitable); count = length[0];
            }
            if (!count) throw std::runtime_error("Invalid SOCKS bound address");
            std::vector<unsigned char> bound(count + 2);
            co_await asio::async_read(remote, asio::buffer(bound), asio::use_awaitable);
            if (closed) co_return;
            ready = true; deadline.cancel();
            spawn(pump(client, remote, true)); spawn(pump(remote, client, false));
        }
        asio::awaitable<void> pump(tcp::socket& source, tcp::socket& targetSocket, bool upload) {
            std::array<std::byte, 16 * 1024> bytes;
            while (!closed) {
                boost::system::error_code error;
                const auto count = co_await source.async_read_some(asio::buffer(bytes), asio::redirect_error(asio::use_awaitable, error));
                if (error == asio::error::eof) {
                    boost::system::error_code ignored; targetSocket.shutdown(tcp::socket::shutdown_send, ignored);
                    if (!closed && tasks > 1) {
                        halfCloseTimer.expires_after(std::chrono::milliseconds(owner.config.halfCloseTimeoutMs));
                        halfCloseTimer.async_wait([self = shared_from_this()](boost::system::error_code timerError) {
                            if (!timerError) self->close();
                        });
                    }
                    co_return; // Preserve TCP FIN half-close and the reverse stream.
                }
                if (error) throw boost::system::system_error(error);
                const auto written = co_await asio::async_write(targetSocket, asio::buffer(bytes.data(), count), asio::redirect_error(asio::use_awaitable, error));
                if (written && owner.traffic) owner.traffic(written, upload);
                if (error) throw boost::system::system_error(error);
            }
        }
        void close() {
            if (closed) return;
            closed = true;
            boost::system::error_code ignored;
            deadline.cancel(); halfCloseTimer.cancel(); resolver.cancel(); client.close(ignored); remote.close(ignored);
        }
    };
    TcpForwarderConfig config;
    Traffic traffic;
    const std::size_t maxConnections, maxRoutes;
    asio::io_context io;
    asio::executor_work_guard<asio::io_context::executor_type> work{asio::make_work_guard(io)};
    tcp::acceptor accept4{io}, accept6{io};
    std::uint16_t listenPort{};
    std::mutex routesLock, stopLock;
    std::unordered_map<std::uint32_t, Route> routes;
    std::unordered_map<std::uint64_t, std::shared_ptr<Connection>> active;
    std::atomic<bool> accepting{true};
    std::uint64_t serial{};
    std::thread executor;

    State(TcpForwarderConfig value, Traffic counters)
        : config(std::move(value)), traffic(std::move(counters)),
          maxConnections(config.maxConnections), maxRoutes(config.maxRoutes) {
        if (!config.socks.proxy.port || config.socks.proxy.address.empty() || config.socks.username.size() > 255 ||
            config.socks.password.size() > 255 || config.socks.handshakeTimeout <= std::chrono::milliseconds::zero() ||
            !maxConnections || !maxRoutes)
            throw std::invalid_argument("Invalid TCP relay configuration");
        // Two loopback listeners avoid exposing a SOCKS ingress on LAN adapters.
        accept4.open(tcp::v4()); accept4.bind({asio::ip::address_v4::loopback(), 0}); accept4.listen();
        listenPort = accept4.local_endpoint().port();
        accept6.open(tcp::v6()); accept6.set_option(asio::ip::v6_only(true));
        accept6.bind({asio::ip::address_v6::loopback(), listenPort}); accept6.listen();
        routes.reserve(maxRoutes); active.reserve(maxConnections);
        acceptNext(accept4, false); acceptNext(accept6, true);
        executor = std::thread([this] { io.run(); });
    }
    static std::uint32_t key(bool ipv6, std::uint16_t port) { return (ipv6 ? 0x10000u : 0u) | port; }
    void acceptNext(tcp::acceptor& listener, bool ipv6) {
        listener.async_accept([this, &listener, ipv6](boost::system::error_code error, tcp::socket client) {
            if (!accepting) return;
            if (!error) {
                boost::system::error_code peerError;
                const auto peer = client.remote_endpoint(peerError);
                std::optional<Route> route;
                if (!peerError) {
                    std::lock_guard lock(routesLock);
                    const auto found = routes.find(key(ipv6, peer.port()));
                    if (found != routes.end()) route = found->second;
                }
                if (route && active.size() < maxConnections) {
                    auto connection = std::make_shared<Connection>(*this, std::move(client), route->target, ++serial);
                    active.emplace(connection->serial, connection); connection->start();
                }
            }
            if (accepting) acceptNext(listener, ipv6);
        });
    }
    bool map(std::uint64_t id, bool ipv6, std::uint16_t port, Endpoint target) {
        std::lock_guard lock(routesLock);
        if (!accepting || !id || !port || !target.port) return false;
        const auto index = key(ipv6, port);
        if (!routes.contains(index) && routes.size() >= maxRoutes) return false;
        routes.insert_or_assign(index, Route{id, std::move(target)});
        return true;
    }
    void unmap(std::uint64_t id) {
        std::lock_guard lock(routesLock);
        for (auto it = routes.begin(); it != routes.end();) {
            if (it->second.id == id) it = routes.erase(it); else ++it;
        }
    }
    void stop() {
        std::lock_guard serialStop(stopLock);
        if (!executor.joinable()) return;
        accepting = false;
        { std::lock_guard lock(routesLock); routes.clear(); }
        asio::post(io, [this] {
            boost::system::error_code ignored; accept4.close(ignored); accept6.close(ignored);
            for (const auto& [id, connection] : active) { (void)id; connection->close(); }
            work.reset();
        });
        executor.join();
    }
};
TcpForwarder::TcpForwarder(TcpForwarderConfig config, Traffic traffic)
    : state_(std::make_unique<State>(std::move(config), std::move(traffic))) {}
TcpForwarder::TcpForwarder(Socks5UdpConfig socks, Traffic traffic, std::size_t connections, std::size_t routes)
    : TcpForwarder(TcpForwarderConfig{std::move(socks), connections, routes}, std::move(traffic)) {}
TcpForwarder::~TcpForwarder() { stop(); }
std::uint16_t TcpForwarder::port() const { return state_->listenPort; }
bool TcpForwarder::map(std::uint64_t id, bool ipv6, std::uint16_t port, Endpoint target) { return state_->map(id, ipv6, port, std::move(target)); }
void TcpForwarder::unmap(std::uint64_t id) { state_->unmap(id); }
void TcpForwarder::stop() { state_->stop(); }
}
