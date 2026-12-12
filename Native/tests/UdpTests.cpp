#include "netch/DirectUdp.hpp"
#include "netch/Socks5Udp.hpp"
#include <boost/asio.hpp>
#include <array>
#include <atomic>
#include <condition_variable>
#include <future>
#include <iostream>
#include <mutex>
#include <thread>

using namespace netch;
namespace {
void testSocks5UdpFamilyIsolation() {
    namespace asio = boost::asio;
    using asio::ip::tcp;
    using asio::ip::udp;
    using namespace std::chrono_literals;

    asio::io_context serverIo;
    auto serverWork = asio::make_work_guard(serverIo);
    tcp::acceptor tcpAcceptor(serverIo, tcp::endpoint(asio::ip::address_v4::loopback(), 0));
    udp::socket relayUdp(serverIo, udp::endpoint(asio::ip::address_v4::loopback(), 0));
    const auto relayPort = relayUdp.local_endpoint().port();

    std::promise<void> closeControl1;
    auto closeControl1Future = closeControl1.get_future().share();

    asio::co_spawn(serverIo, [&]() -> asio::awaitable<void> {
        std::array<std::byte, 2048> buf{};
        udp::endpoint sender;
        for (;;) {
            boost::system::error_code ec;
            const auto n = co_await relayUdp.async_receive_from(asio::buffer(buf), sender, asio::redirect_error(asio::use_awaitable, ec));
            if (ec) co_return;
            co_await relayUdp.async_send_to(asio::buffer(buf.data(), n), sender, asio::redirect_error(asio::use_awaitable, ec));
            if (ec) co_return;
        }
    }, [](std::exception_ptr) {});

    std::shared_ptr<tcp::socket> control1;
    asio::co_spawn(serverIo, [&]() -> asio::awaitable<void> {
        auto readHelloAndAssociate = [](tcp::socket& sock) -> asio::awaitable<void> {
            std::array<unsigned char, 3> hello{};
            co_await asio::async_read(sock, asio::buffer(hello), asio::use_awaitable);
            const std::array<unsigned char, 2> methodOk{5, 0};
            co_await asio::async_write(sock, asio::buffer(methodOk), asio::use_awaitable);
            std::array<unsigned char, 10> req{};
            co_await asio::async_read(sock, asio::buffer(req), asio::use_awaitable);
        };

        // Connection 1 (IPv4): succeeds and stays open.
        control1 = std::make_shared<tcp::socket>(serverIo);
        co_await tcpAcceptor.async_accept(*control1, asio::use_awaitable);
        co_await readHelloAndAssociate(*control1);
        const std::array<unsigned char, 10> okReply{
            5, 0, 0, 1, 127, 0, 0, 1,
            static_cast<unsigned char>(relayPort >> 8), static_cast<unsigned char>(relayPort & 0xff)
        };
        co_await asio::async_write(*control1, asio::buffer(okReply), asio::use_awaitable);

        // Connection 2 (IPv6): fails UDP ASSOCIATE and closes.
        tcp::socket control2(serverIo);
        boost::system::error_code ec;
        co_await tcpAcceptor.async_accept(control2, asio::redirect_error(asio::use_awaitable, ec));
        if (!ec) {
            co_await readHelloAndAssociate(control2);
            const std::array<unsigned char, 10> failReply{5, 1, 0, 1, 0, 0, 0, 0, 0, 0};
            co_await asio::async_write(control2, asio::buffer(failReply), asio::redirect_error(asio::use_awaitable, ec));
            control2.close(ec);
        }
    }, [](std::exception_ptr) {});

    std::thread serverThread([&] { serverIo.run(); });

    asio::io_context clientIo;
    auto clientWork = asio::make_work_guard(clientIo);
    std::mutex mutex;
    std::condition_variable cv;
    std::size_t receivedCount = 0;
    std::atomic<int> readyCount{0};
    std::atomic<bool> failed{false};

    Socks5UdpConfig cfg;
    cfg.proxy = {"127.0.0.1", tcpAcceptor.local_endpoint().port()};
    cfg.handshakeTimeout = 1000ms;

    auto client = Socks5Udp::create(clientIo, cfg,
        [&](Endpoint, std::span<const std::byte>) {
            { std::lock_guard lock(mutex); ++receivedCount; }
            cv.notify_all();
        },
        [&](std::error_code err) {
            if (err) { failed = true; cv.notify_all(); }
            else { ++readyCount; cv.notify_all(); }
        });

    std::thread clientThread([&] { clientIo.run(); });

    const auto payload = std::make_shared<const std::vector<std::byte>>(
        std::vector<std::byte>{std::byte{'p'}, std::byte{'i'}, std::byte{'n'}, std::byte{'g'}});
    if (!client->trySend({"127.0.0.1", 7777}, payload, {})) throw std::runtime_error("IPv4 send admission failed");
    {
        std::unique_lock lock(mutex);
        if (!cv.wait_for(lock, 3s, [&] { return receivedCount == 1; }))
            throw std::runtime_error("IPv4 SOCKS5 UDP echo timed out");
    }
    if (failed || readyCount != 1) throw std::runtime_error("unexpected IPv4 SOCKS5 status");

    // Trigger IPv6 family failure and wait until Group isolates it.
    (void)client->trySend({"::1", 7777}, payload, {});
    const auto isolateDeadline = std::chrono::steady_clock::now() + 3s;
    bool ipv6Isolated = false;
    while (std::chrono::steady_clock::now() < isolateDeadline) {
        if (!client->trySend({"::1", 7777}, payload, {})) { ipv6Isolated = true; break; }
        std::this_thread::sleep_for(10ms);
    }
    if (!ipv6Isolated) throw std::runtime_error("IPv6 family failure was not isolated");
    if (failed) throw std::runtime_error("IPv6 failure collapsed healthy IPv4 SOCKS5 UDP association");

    // IPv4 must still work after IPv6 family failed.
    if (!client->trySend({"127.0.0.1", 7777}, payload, {})) throw std::runtime_error("IPv4 send failed after IPv6 isolation");
    {
        std::unique_lock lock(mutex);
        if (!cv.wait_for(lock, 3s, [&] { return receivedCount == 2; }))
            throw std::runtime_error("IPv4 SOCKS5 UDP echo failed after IPv6 isolation");
    }

    // Closing the remaining IPv4 control socket must now notify Group failure.
    asio::post(serverIo, [&] {
        if (control1) { boost::system::error_code ignored; control1->close(ignored); }
    });
    {
        std::unique_lock lock(mutex);
        if (!cv.wait_for(lock, 3s, [&] { return failed.load(); }))
            throw std::runtime_error("Group did not report failure when last healthy association closed");
    }

    std::promise<void> stopped;
    client->stop([&](std::error_code) { stopped.set_value(); });
    if (stopped.get_future().wait_for(3s) != std::future_status::ready) throw std::runtime_error("Socks5Udp stop timed out");
    clientWork.reset();
    clientThread.join();

    boost::system::error_code ignored;
    tcpAcceptor.close(ignored);
    relayUdp.close(ignored);
    serverWork.reset();
    serverIo.stop();
    serverThread.join();
    std::cout << "PASS Socks5Udp IPv4/IPv6 failure isolation and last-association failure reporting\n";
}
}
int main() {
    try {
        for (const auto* host : {"127.0.0.1", "::1"}) {
            boost::asio::io_context io;
            auto work = boost::asio::make_work_guard(io);
            std::promise<void> received, clientStopped, serverStopped;
            std::shared_ptr<DirectUdp> server;
            std::atomic<int> replies{};
            const std::vector<std::byte> opaque{std::byte{0}, std::byte{255}, std::byte{42}};
            server = DirectUdp::bind(io, {host, 0}, [&](Endpoint peer, std::span<const std::byte> bytes) {
                auto packet = std::make_shared<const std::vector<std::byte>>(bytes.begin(), bytes.end());
                if (!server->trySend(peer, packet, [](auto) {})) std::terminate();
            });
            auto client = DirectUdp::bind(io, {host, 0}, [&](Endpoint peer, std::span<const std::byte> bytes) {
                if (peer != server->localEndpoint() ||
                    (!bytes.empty() && !std::equal(bytes.begin(), bytes.end(), opaque.begin(), opaque.end()))) std::terminate();
                if (++replies == 2) received.set_value();
            }, 2);
            const auto port = client->localEndpoint().port;
            if (!client->trySend(server->localEndpoint(), std::make_shared<const std::vector<std::byte>>(opaque), {}) ||
                !client->trySend(server->localEndpoint(), std::make_shared<const std::vector<std::byte>>(), {}) ||
                client->trySend(server->localEndpoint(), std::make_shared<const std::vector<std::byte>>(opaque), {})) return 1;
            std::jthread executor([&] { io.run(); });
            const bool success = received.get_future().wait_for(std::chrono::seconds(3)) == std::future_status::ready;
            client->stop([&](auto) { clientStopped.set_value(); });
            server->stop([&](auto) { serverStopped.set_value(); });
            if (clientStopped.get_future().wait_for(std::chrono::seconds(3)) != std::future_status::ready ||
                serverStopped.get_future().wait_for(std::chrono::seconds(3)) != std::future_status::ready) std::terminate();
            if (client->trySend(server->localEndpoint(), std::make_shared<const std::vector<std::byte>>(), {})) return 1;
            work.reset(); executor.join();
            if (!success || client->localEndpoint().port != port) return 1;
            // Closing and draining releases the source port for a new session.
            auto replacement = DirectUdp::bind(io, {host, port}, {});
            io.restart(); replacement->stop({}); io.run();
            std::cout << "PASS " << host << " opaque/empty echo, bounded admission, source-port reuse, stop/drain\n";
        }
        {
            boost::asio::io_context io;
            auto disposable = DirectUdp::bind(io, {"127.0.0.1", 0}, {});
            const auto endpoint = disposable->localEndpoint();
            std::weak_ptr<DirectUdp> observer = disposable;
            disposable.reset(); // RAII must also work without an explicit stop.
            io.run();
            if (!observer.expired()) return 1;
            auto rebound = DirectUdp::bind(io, endpoint, {});
            io.restart(); rebound->stop({}); io.run();
            std::cout << "PASS dropping last handle cancels receive and releases socket\n";
        }
        testSocks5UdpFamilyIsolation();
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
