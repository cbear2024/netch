#include "netch/DirectUdp.hpp"
#include "netch/Socks5Udp.hpp"
#include "netch/TcpForwarder.hpp"
#include "netch/UdpForwarder.hpp"
#include <boost/asio.hpp>
#include <condition_variable>
#include <future>
#include <iostream>
#include <mutex>
#include <thread>

using namespace netch;
namespace asio = boost::asio;
using asio::ip::tcp;
using namespace std::chrono_literals;
void check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
template<class T> T await(std::future<T> future) { check(future.wait_for(4s) == std::future_status::ready, "operation timed out"); return future.get(); }
struct Runner {
    asio::io_context io;
    asio::executor_work_guard<asio::io_context::executor_type> work{asio::make_work_guard(io)};
    std::thread thread;
    void start() { thread = std::thread([this] { io.run(); }); }
    ~Runner() { work.reset(); io.stop(); if (thread.joinable()) thread.join(); }
};
std::shared_ptr<DirectUdp> echoUdp(asio::io_context& io, const char* host, bool dns = false) {
    auto weak = std::make_shared<std::weak_ptr<DirectUdp>>();
    auto result = DirectUdp::bind(io, {host, 0}, [weak, dns](Endpoint peer, auto bytes) {
        auto data = std::make_shared<std::vector<std::byte>>(bytes.begin(), bytes.end());
        if (dns && data->size() >= 12) (*data)[2] |= std::byte{0x80};
        const auto socket = weak->lock();
        if (socket) check(socket->trySend(peer, data, {}), "echo server admission failed");
    });
    *weak = result; return result;
}
asio::awaitable<void> echoTcpSession(tcp::socket socket) {
    std::vector<std::byte> data;
    std::array<std::byte, 16384> chunk;
    for (;;) {
        boost::system::error_code error;
        const auto count = co_await socket.async_read_some(asio::buffer(chunk), asio::redirect_error(asio::use_awaitable, error));
        if (error == asio::error::eof) break;
        if (error) co_return;
        check(data.size() + count <= 128 * 1024, "echo input exceeded bound");
        data.insert(data.end(), chunk.begin(), chunk.begin() + count);
    }
    co_await asio::async_write(socket, asio::buffer(data), asio::use_awaitable);
    boost::system::error_code ignored; socket.shutdown(tcp::socket::shutdown_send, ignored);
}
asio::awaitable<void> listenTcp(std::shared_ptr<tcp::acceptor> listener) {
    for (;;) {
        boost::system::error_code error;
        auto client = co_await listener->async_accept(asio::redirect_error(asio::use_awaitable, error));
        if (error) co_return;
        asio::co_spawn(listener->get_executor(), echoTcpSession(std::move(client)), [](std::exception_ptr) {});
    }
}
std::vector<std::byte> readToFin(tcp::socket& client) {
    client.non_blocking(true);
    std::vector<std::byte> result; std::array<std::byte, 16384> buffer;
    const auto end = std::chrono::steady_clock::now() + 4s;
    while (std::chrono::steady_clock::now() < end) {
        boost::system::error_code error;
        const auto count = client.read_some(asio::buffer(buffer), error);
        if (error == asio::error::eof) return result;
        if (error == asio::error::would_block || error == asio::error::try_again) { std::this_thread::sleep_for(1ms); continue; }
        if (error) throw boost::system::system_error(error);
        result.insert(result.end(), buffer.begin(), buffer.begin() + count);
        check(result.size() < 128 * 1024, "unbounded TCP response");
    }
    throw std::runtime_error("TCP FIN timed out");
}
void udp(Socks5UdpConfig config, bool fullDatagram) {
    Runner runner;
    auto server4 = echoUdp(runner.io, "127.0.0.1"), server6 = echoUdp(runner.io, "::1");
    std::mutex mutex; std::condition_variable changed;
    std::vector<std::pair<Endpoint, std::vector<std::byte>>> received;
    std::error_code failed;
    auto proxy = Socks5Udp::create(runner.io, config, [&](auto peer, auto payload) {
        { std::lock_guard lock(mutex); received.emplace_back(peer, std::vector<std::byte>(payload.begin(), payload.end())); }
        changed.notify_all();
    }, [&](auto error) { if (error) { { std::lock_guard lock(mutex); failed = error; } changed.notify_all(); } });
    std::size_t expected = 0;
    runner.start();
    for (const auto& server : {server4, server6}) for (const auto size : {0u, 2u, 4096u, fullDatagram ? 65400u : 12000u}) {
        auto payload = std::make_shared<std::vector<std::byte>>(size);
        for (std::size_t i = 0; i < size; ++i) (*payload)[i] = std::byte(i & 255);
        check(proxy->trySend(server->localEndpoint(), payload, {}), "SOCKS send admission failed");
        std::unique_lock lock(mutex);
        if (!changed.wait_for(lock, 5s, [&] { return failed || received.size() > expected; }))
            throw std::runtime_error("SOCKS datagram timed out: " + server->localEndpoint().address + " payload=" + std::to_string(size));
        if (failed) throw std::runtime_error("SOCKS transport failed: " + failed.message() + " target=" + server->localEndpoint().address + " payload=" + std::to_string(size));
        check(!failed && received[expected].first == server->localEndpoint() && received[expected].second == *payload, "SOCKS UDP payload/source changed");
        ++expected;
    }
    std::promise<void> stopped;
    proxy->stop([&](auto) { stopped.set_value(); }); await(stopped.get_future());
    check(!proxy->trySend(server4->localEndpoint(), std::make_shared<const std::vector<std::byte>>(), {}), "SOCKS accepted after stop");
    std::cout << "PASS native SOCKS UDP auth, dual-stack, 0/2/4096/" << (fullDatagram ? 65400 : 12000) << " bytes, control lifetime\n";
}
void failure(Socks5UdpConfig config, bool explicitStop) {
    Runner runner;
    config.handshakeTimeout = 250ms;
    std::promise<void> failed, stopped;
    std::atomic<bool> recorded{};
    std::atomic<int> completed{};
    auto proxy = Socks5Udp::create(runner.io, config, [](auto, auto) {}, [&](auto error) { if (error && !recorded.exchange(true)) failed.set_value(); });
    for (int i = 0; i < 2; ++i) check(proxy->trySend({"127.0.0.1", 9000}, std::make_shared<const std::vector<std::byte>>(), [&](auto) { ++completed; }), "pre-handshake admission");
    runner.start();
    if (!explicitStop) await(failed.get_future()); else std::this_thread::sleep_for(30ms);
    const auto before = std::chrono::steady_clock::now();
    proxy->stop([&](auto) { stopped.set_value(); }); await(stopped.get_future());
    check(std::chrono::steady_clock::now() - before < 1s && completed == 2, "failed/slow handshake did not drain");
    if (explicitStop) {
        TcpForwarder relay(config);
        tcp::socket client(runner.io); client.open(tcp::v4()); client.bind({asio::ip::address_v4::loopback(), 0});
        check(relay.map(1, false, client.local_endpoint().port(), {"127.0.0.1", 9000}), "stalled TCP mapping");
        client.connect({asio::ip::address_v4::loopback(), relay.port()});
        std::this_thread::sleep_for(30ms);
        const auto beforeTcp = std::chrono::steady_clock::now();
        relay.stop();
        check(std::chrono::steady_clock::now() - beforeTcp < 1s, "TCP stop waited for stalled SOCKS handshake");
    }
    std::cout << "PASS native SOCKS failure/timeout/stop cancels and drains pending packets\n";
}
void forwarding(Socks5UdpConfig config) {
    Runner runner;
    auto game = echoUdp(runner.io, "127.0.0.1"), dns = echoUdp(runner.io, "127.0.0.1", true);
    runner.start();
    for (const bool proxiedDns : {true, false}) {
        std::mutex mutex; std::condition_variable changed; std::size_t count = 0;
        UdpForwarderConfig value; value.socks = config; value.dns = dns->localEndpoint(); value.proxyDns = proxiedDns;
        UdpForwarder bridge(value, [&](auto id, const Endpoint& source, auto bytes, auto options) {
            check((id == 1 || id == 2) && options.size() == 3 && options[0] == std::byte{99}, "forwarder endpoint/options changed");
            if (source.port == 53) check(source.address == "8.8.8.8" && bytes[0] == std::byte{0x12} && bytes[1] == std::byte{0x34}, "DNS target/ID changed");
            else check(source == game->localEndpoint() && bytes.size() == 3 && bytes[2] == std::byte{255}, "game payload changed");
            { std::lock_guard lock(mutex); ++count; } changed.notify_all(); return true;
        });
        check(bridge.open(1, true, true) && bridge.open(2, true, true), "forwarder open");
        const std::array<std::byte, 3> options{std::byte{99}, std::byte{0}, std::byte{7}};
        const std::array<std::byte, 3> opaque{std::byte{0}, std::byte{1}, std::byte{255}};
        check(bridge.submit(1, game->localEndpoint(), opaque, options) == UdpAdmission::Queued, "game submission");
        std::vector<std::byte> query(12); query[0] = std::byte{0x12}; query[1] = std::byte{0x34};
        query[5] = std::byte{1}; query.insert(query.end(), {std::byte{1}, std::byte{'a'}, std::byte{0}, std::byte{0}, std::byte{1}, std::byte{0}, std::byte{1}});
        for (auto id : {1, 2}) check(bridge.submit(id, {"8.8.8.8", 53}, query, options) == UdpAdmission::Queued, "DNS submission");
        { std::unique_lock lock(mutex); check(changed.wait_for(lock, 4s, [&] { return count == 3; }), "bridge replies timed out"); }
        bridge.stop();
        const auto stats = bridge.stats();
        check(stats.sentBytes == 41 && stats.receivedBytes == 41, "forwarder traffic counters are not actual payload bytes");
    }
    std::cout << "PASS actual game UDP, shared/direct DNS, correlation/options, measured byte counters\n";
}
void tcpRelay(Socks5UdpConfig config) {
    Runner runner;
    auto target4 = std::make_shared<tcp::acceptor>(runner.io, tcp::endpoint(asio::ip::address_v4::loopback(), 0));
    auto target6 = std::make_shared<tcp::acceptor>(runner.io, tcp::endpoint(asio::ip::address_v6::loopback(), 0));
    asio::co_spawn(runner.io, listenTcp(target4), [](std::exception_ptr) {});
    asio::co_spawn(runner.io, listenTcp(target6), [](std::exception_ptr) {}); runner.start();
    std::atomic<std::size_t> upload{}, download{};
    TcpForwarder relay(config, [&](auto size, bool up) { if (up) upload += size; else download += size; });
    std::uint64_t id = 100;
    for (const bool ipv6 : {false, true}) for (const auto& destination : {target4, target6}) {
        tcp::socket client(runner.io); client.open(ipv6 ? tcp::v6() : tcp::v4());
        const auto host = asio::ip::make_address(ipv6 ? "::1" : "127.0.0.1");
        client.bind({host, 0}); const auto sourcePort = client.local_endpoint().port();
        const auto target = destination->local_endpoint();
        check(relay.map(id, ipv6, sourcePort, {target.address().to_string(), target.port()}), "TCP route mapping");
        // A late close for an older endpoint must not remove its replacement.
        check(relay.map(id + 1, ipv6, sourcePort, {target.address().to_string(), target.port()}), "TCP route replacement");
        relay.unmap(id); id += 2;
        client.connect({host, relay.port()});
        std::vector<std::byte> bytes(16384);
        for (std::size_t n = 0; n < bytes.size(); ++n) bytes[n] = std::byte(n & 255);
        asio::write(client, asio::buffer(bytes)); client.shutdown(tcp::socket::shutdown_send);
        check(readToFin(client) == bytes, "TCP CONNECT/FIN half-close lost response");
    }
    relay.stop();
    check(upload == 65536 && download == 65536, "TCP traffic byte counters incorrect");
    std::cout << "PASS native TCP CONNECT, dual-stack loopback, route generations, FIN half-close, byte counters\n";
}
int main(int argc, char** argv) {
    try {
        check(argc >= 6, "Usage: tests host port username password mode");
        Socks5UdpConfig config; config.proxy = {argv[1], static_cast<std::uint16_t>(std::stoi(argv[2]))};
        config.username = argv[3]; config.password = argv[4];
        const std::string mode = argv[5];
        if (mode == "failure" || mode == "stop") failure(config, mode == "stop");
        else { udp(config, mode == "full"); if (mode == "normal") { forwarding(config); tcpRelay(config); } }
        return 0;
    } catch (const std::exception& error) { std::cerr << "FAIL " << error.what() << '\n'; return 1; }
}
