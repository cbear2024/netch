#include "netch/TcpForwarder.hpp"
#include "netch/UdpForwarder.hpp"
#include <boost/asio.hpp>
#include <condition_variable>
#include <future>
#include <iostream>
#include <mutex>

using namespace netch;
using namespace std::chrono_literals;
void require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
template<class T> T await(std::future<T> future) {
    require(future.wait_for(3s) == std::future_status::ready, "executor operation timed out");
    return future.get();
}
struct Manual final : IDatagramTransport {
    struct Pending { std::shared_ptr<const std::vector<std::byte>> bytes; Completion completion; };
    boost::asio::io_context& io;
    Receive receive;
    Socks5Udp::Status status;
    SessionKey key;
    std::vector<Pending> pending;
    std::function<void(std::byte)> observeSend;
    Manual(boost::asio::io_context& value, SessionKey session, Receive incoming, Socks5Udp::Status event)
        : io(value), receive(std::move(incoming)), status(std::move(event)), key(std::move(session)) {}
    bool trySend(Endpoint, std::shared_ptr<const std::vector<std::byte>> bytes, Completion completion) override {
        if (observeSend) observeSend(bytes->front());
        pending.push_back({std::move(bytes), std::move(completion)}); return true;
    }
    void stop(Completion complete) override {
        flushNow(std::make_error_code(std::errc::operation_canceled));
        if (complete) complete({});
    }
    void flushNow(std::error_code error = {}) {
        auto copy = std::move(pending); pending.clear();
        for (auto& packet : copy) if (packet.completion) packet.completion(error);
    }
    template<class F> auto run(F function) {
        using Result = std::invoke_result_t<F>;
        std::promise<Result> result; auto future = result.get_future();
        boost::asio::post(io, [function = std::move(function), result = std::move(result)]() mutable {
            try {
                if constexpr (std::is_void_v<Result>) { function(); result.set_value(); }
                else result.set_value(function());
            } catch (...) { result.set_exception(std::current_exception()); }
        });
        return await(std::move(future));
    }
    std::vector<std::vector<std::byte>> packets() {
        return run([this] { std::vector<std::vector<std::byte>> result; for (const auto& item : pending) result.push_back(*item.bytes); return result; });
    }
    void emit(Endpoint source, std::vector<std::byte> bytes) { run([&, bytes = std::move(bytes)] { receive(source, bytes); }); }
    void flush() { run([this] { flushNow(); }); }
};
struct Factory {
    std::mutex mutex;
    std::condition_variable changed;
    std::vector<std::shared_ptr<Manual>> made;
    std::function<void(std::byte)> observeSend;
    UdpForwarder::Factory adapter() {
        return [this](auto& io, const SessionKey& key, auto receive, auto status) {
            auto value = std::make_shared<Manual>(io, key, std::move(receive), std::move(status));
            value->observeSend = observeSend;
            { std::lock_guard lock(mutex); made.push_back(value); }
            changed.notify_all(); return value;
        };
    }
    std::shared_ptr<Manual> at(std::size_t index) {
        std::unique_lock lock(mutex);
        require(changed.wait_for(lock, 3s, [&] { return made.size() > index; }), "adapter was not created");
        return made[index];
    }
};
struct Received { std::uint64_t id; Endpoint source; std::vector<std::byte> bytes, options; };
void testGamePriority() {
    std::vector<std::byte> order;
    Factory factory;
    factory.observeSend = [&](std::byte tag) { order.push_back(tag); };
    UdpForwarderConfig config;
    config.prioritizeGameUdp = true;
    config.maxPackets = 16;
    UdpForwarder bridge(config, {}, {}, factory.adapter());
    require(bridge.open(1, true, false) && bridge.open(2, true, false), "open priority test sockets");
    const Endpoint peer{"127.0.0.1", 9999};
    const auto submit = [&](std::uint64_t id, std::byte tag, std::size_t size) {
        const std::vector<std::byte> payload(size, tag);
        require(bridge.submit(id, peer, payload, {}) == UdpAdmission::Queued, "priority test packet rejected");
    };
    submit(1, std::byte{1}, 1);
    const auto small = factory.at(0);
    small->flush();
    submit(1, std::byte{2}, 1);
    small->flush();
    submit(1, std::byte{3}, 1);
    small->flush();

    // Build a deterministic queue while the executor waits between handlers.
    std::promise<void> release, entered;
    auto gate = release.get_future();
    auto ready = entered.get_future();
    boost::asio::post(small->io, [gate = std::move(gate), &entered]() mutable {
        entered.set_value();
        gate.wait();
    });
    await(std::move(ready));
    submit(2, std::byte{20}, 1000);
    for (unsigned i = 4; i <= 9; ++i) submit(1, std::byte(i), 1);
    submit(1, std::byte{21}, 1000);
    release.set_value();
    small->run([&] {
        const std::vector<std::byte> expected{
            std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}, std::byte{5}, std::byte{6},
            std::byte{7}, std::byte{20}, std::byte{8}, std::byte{9}, std::byte{21}};
        require(order == expected, "small UDP scheduling, fairness or per-socket ordering incorrect");
    });
    require(bridge.stats().prioritySent == 0, "counted priority packets before send completed");
    small->flush();
    require(bridge.stats().prioritySent == 6, "did not count successful priority sends");
    bridge.stop();
}
void testTcpHalfCloseCleanup() {
    namespace asio = boost::asio;
    using asio::ip::tcp;
    asio::io_context serverIo;
    auto serverWork = asio::make_work_guard(serverIo);
    tcp::acceptor acceptor(serverIo, tcp::endpoint(asio::ip::address_v4::loopback(), 0));
    const auto mockPort = acceptor.local_endpoint().port();

    std::promise<void> firstHalfClosed;
    std::vector<std::shared_ptr<tcp::socket>> heldSockets;
    std::mutex socketsMutex;

    auto socksHandshake = [](tcp::socket& remote) -> asio::awaitable<void> {
        std::array<unsigned char, 3> hello{};
        co_await asio::async_read(remote, asio::buffer(hello), asio::use_awaitable);
        const std::array<unsigned char, 2> methodOk{5, 0};
        co_await asio::async_write(remote, asio::buffer(methodOk), asio::use_awaitable);
        std::array<unsigned char, 10> req{};
        co_await asio::async_read(remote, asio::buffer(req), asio::use_awaitable);
        const std::array<unsigned char, 10> reply{5, 0, 0, 1, 127, 0, 0, 1, 0, 1};
        co_await asio::async_write(remote, asio::buffer(reply), asio::use_awaitable);
    };

    asio::co_spawn(serverIo, [&]() -> asio::awaitable<void> {
        // Connection 1: complete handshake, read until client FIN, then intentionally hold socket open (silent NAT drop).
        auto remote1 = std::make_shared<tcp::socket>(serverIo);
        co_await acceptor.async_accept(*remote1, asio::use_awaitable);
        { std::lock_guard lock(socketsMutex); heldSockets.push_back(remote1); }
        co_await socksHandshake(*remote1);
        std::array<char, 64> buf{};
        for (;;) {
            boost::system::error_code ec;
            co_await remote1->async_read_some(asio::buffer(buf), asio::redirect_error(asio::use_awaitable, ec));
            if (ec) break;
        }
        firstHalfClosed.set_value();

        // Connection 2: verify maxConnections=1 slot was freed and normal relay still works.
        auto remote2 = std::make_shared<tcp::socket>(serverIo);
        boost::system::error_code acceptEc;
        co_await acceptor.async_accept(*remote2, asio::redirect_error(asio::use_awaitable, acceptEc));
        if (acceptEc) co_return;
        co_await socksHandshake(*remote2);
        std::array<char, 2> ping{};
        co_await asio::async_read(*remote2, asio::buffer(ping), asio::use_awaitable);
        co_await asio::async_write(*remote2, asio::buffer(ping), asio::use_awaitable);
        boost::system::error_code ignored;
        remote2->shutdown(tcp::socket::shutdown_both, ignored);
        remote2->close(ignored);
    }, [](std::exception_ptr) {});

    std::thread serverThread([&] { serverIo.run(); });

    TcpForwarderConfig config;
    config.socks.proxy = {"127.0.0.1", mockPort};
    config.maxConnections = 1;
    config.halfCloseTimeoutMs = 120;
    config.keepAliveTimeMs = 30000;
    config.keepAliveIntervalMs = 10000;
    TcpForwarder relay(config);

    asio::io_context clientIo;
    tcp::socket client1(clientIo);
    client1.open(tcp::v4());
    client1.bind({asio::ip::address_v4::loopback(), 0});
    require(relay.map(1, false, client1.local_endpoint().port(), {"127.0.0.1", 8080}), "map half-close test route");
    client1.connect({asio::ip::address_v4::loopback(), relay.port()});
    asio::write(client1, asio::buffer(std::string_view{"hi"}));
    client1.shutdown(tcp::socket::shutdown_send);

    await(firstHalfClosed.get_future());

    client1.non_blocking(true);
    bool closedByTimeout = false;
    const auto deadline = std::chrono::steady_clock::now() + 2s;
    while (std::chrono::steady_clock::now() < deadline) {
        boost::system::error_code ec;
        std::array<char, 16> tmp{};
        client1.read_some(asio::buffer(tmp), ec);
        if (ec == asio::error::would_block || ec == asio::error::try_again) {
            std::this_thread::sleep_for(5ms);
            continue;
        }
        closedByTimeout = static_cast<bool>(ec);
        break;
    }
    require(closedByTimeout, "half-closed TCP connection was not cleaned up after halfCloseTimeoutMs");
    std::this_thread::sleep_for(20ms); // Allow pump coroutine unwind to erase active slot.

    tcp::socket client2(clientIo);
    client2.open(tcp::v4());
    client2.bind({asio::ip::address_v4::loopback(), 0});
    require(relay.map(2, false, client2.local_endpoint().port(), {"127.0.0.1", 8080}), "map second TCP route");
    client2.connect({asio::ip::address_v4::loopback(), relay.port()});
    asio::write(client2, asio::buffer(std::string_view{"ok"}));
    std::array<char, 2> pong{};
    asio::read(client2, asio::buffer(pong));
    require(pong[0] == 'o' && pong[1] == 'k', "second TCP connection failed after half-close slot cleanup");

    relay.stop();
    {
        std::lock_guard lock(socketsMutex);
        for (auto& s : heldSockets) { boost::system::error_code ignored; s->close(ignored); }
    }
    boost::system::error_code ignored;
    acceptor.close(ignored);
    serverWork.reset();
    serverIo.stop();
    serverThread.join();
}
int main() {
    try {
        Factory factory;
        std::vector<Received> received;
        UdpForwarderConfig config;
        config.maxEndpoints = 2; config.maxPackets = 4; config.maxDnsQueries = 2;
        UdpForwarder bridge(config, [&](auto id, const auto& source, auto bytes, auto options) {
            received.push_back({id, source, {bytes.begin(), bytes.end()}, {options.begin(), options.end()}}); return true;
        }, {}, factory.adapter());
        const Endpoint peer{"127.0.0.1", 9999};
        std::vector<std::byte> payload{std::byte{0}, std::byte{255}}, options{std::byte{42}, std::byte{17}};
        require(bridge.open(1, true, true, {"127.0.0.1", 12345}), "open game endpoint");
        require(bridge.open(2, false, true), "open DNS-only endpoint");
        require(!bridge.open(3, true, true), "endpoint capacity exceeded");
        require(bridge.submit(3, peer, payload, options) == UdpAdmission::Dropped, "unknown endpoint leaked directly");
        require(bridge.submit(2, peer, payload, options) == UdpAdmission::Bypass, "non-selected traffic did not bypass");
        require(bridge.submit(2, {peer.address, 53}, payload, options) == UdpAdmission::Bypass, "private UDP/53 misclassified as DNS");
        for (int n = 0; n < 4; ++n) require(bridge.submit(1, {peer.address, std::uint16_t(n == 0 ? 53 : 9999)}, payload, options) == UdpAdmission::Queued, "packet admission failed");
        require(bridge.submit(1, peer, payload, options) == UdpAdmission::Dropped, "packet pool exceeded capacity");
        const auto first = factory.at(0);
        require(first->key.local.port == 12345, "original source identity lost");
        payload[1] = std::byte{1}; options[0] = std::byte{2};
        const auto copied = first->packets();
        require(copied.size() == 4 && copied[0][1] == std::byte{255}, "borrowed caller memory after return");
        bridge.close(1); require(bridge.open(1, true, true), "reuse endpoint ID");
        first->emit(peer, {std::byte{55}});
        require(received.empty(), "late old-generation packet injected into reused endpoint");
        first->flush();
        require(bridge.submit(1, peer, payload, options) == UdpAdmission::Queued, "pool not recycled");
        const auto second = factory.at(1);
        require(first->key.generation != second->key.generation, "endpoint generation reused");
        second->emit(peer, {std::byte{77}});
        require(received.size() == 1 && received[0].bytes[0] == std::byte{77} && received[0].options == options, "new-generation response/options incorrect");
        second->flush();
        second->run([&] { second->status(std::make_error_code(std::errc::connection_reset)); });
        require(bridge.submit(1, peer, payload, options) == UdpAdmission::Queued, "cooldown admission");
        second->run([] {}); // Process the queued packet while the proxy is cooling down.
        { std::lock_guard lock(factory.mutex); require(factory.made.size() == 2, "proxy retried for every game packet"); }

        std::vector<std::byte> dns(12); dns[0] = std::byte{0x12}; dns[1] = std::byte{0x34}; dns[5] = std::byte{1};
        dns.insert(dns.end(), {std::byte{1}, std::byte{'a'}, std::byte{0}, std::byte{0}, std::byte{1}, std::byte{0}, std::byte{1}});
        const Endpoint originalDns{"8.8.8.8", 53};
        require(bridge.submit(1, originalDns, dns, options) == UdpAdmission::Queued, "DNS query 1 rejected");
        require(bridge.submit(2, originalDns, dns, {}) == UdpAdmission::Queued, "DNS query 2 rejected");
        const auto sharedDns = factory.at(2);
        auto queries = sharedDns->packets();
        require(queries.size() == 2 && queries[0] != queries[1], "DNS wire IDs collided across processes");
        queries[0][2] = std::byte{0x80}; queries[1][2] = std::byte{0x80};
        sharedDns->emit({"9.9.9.9", 53}, queries[0]);
        require(received.size() == 1, "DNS response accepted from unrelated server");
        sharedDns->emit(config.dns, queries[1]); sharedDns->emit(config.dns, queries[0]);
        require(received.size() == 3 && received[1].id == 2 && received[2].id == 1, "DNS response sent to wrong endpoint");
        auto answer = dns; answer[2] = std::byte{0x80};
        require(received[1].bytes == answer, "DNS transaction ID was not restored");
        require(received[2].source == originalDns && received[2].options == options, "original DNS target/options lost");
        bridge.stop();
        second->receive(peer, payload); // All executors joined; emulate an ill-behaved late adapter.
        require(received.size() == 3, "injection followed stop barrier");
        require(bridge.submit(1, peer, payload, {}) == UdpAdmission::Dropped, "admission continued after stop");
        testGamePriority();
        testTcpHalfCloseCleanup();
        std::cout << "PASS bounded pool/endpoints, adapter injection, owned copies, endpoint reuse, DNS multiplex/source/ID/options, stop barrier, TCP half-close cleanup\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << "FAIL " << error.what() << '\n'; return 1; }
}
