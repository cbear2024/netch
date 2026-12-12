#include "netch/BoundedQueue.hpp"
#include "netch/BufferPool.hpp"
#include "netch/Protocol.hpp"
#include "netch/SessionTable.hpp"
#include "netch/SocksDatagram.hpp"
#include "netch/DnsQuery.hpp"
#include <atomic>
#include <array>
#include <iostream>
#include <random>
#include <stdexcept>
#include <thread>

using namespace netch;
void check(bool condition, const char* message) { if (!condition) throw std::runtime_error(message); }
int main() {
    try {
        check(protocols().size() == 18, "protocol catalog incomplete");
        check(bool(selectProtocol(Protocol::Tuic5, Plane::Datagram)), "TUIC selection");
        check(!selectProtocol(Protocol::Http, Plane::Datagram), "TCP adapter accepted game UDP");
        check(!selectProtocol(Protocol::WireGuard, Plane::IpTunnel), "unimplemented tunnel advertised");
        check(!selectProtocol(Protocol::Socks5, Plane::IpTunnel), "SOCKS accepted IP packets");
        std::vector<std::byte> dns(12); dns[5] = std::byte{1};
        dns.insert(dns.end(), {std::byte{1}, std::byte{'a'}, std::byte{0}, std::byte{0}, std::byte{1}, std::byte{0}, std::byte{1}});
        check(isDnsQuery(dns), "valid DNS query not recognized");
        for (std::size_t size = 0; size < dns.size(); ++size) check(!isDnsQuery(std::span(dns).first(size)), "truncated game UDP on port 53 misclassified");
        auto response = dns; response[2] = std::byte{0x80}; check(!isDnsQuery(response), "DNS response classified as query");
        auto pointerLoop = dns; pointerLoop[12] = std::byte{0xc0}; pointerLoop[13] = std::byte{12};
        check(!isDnsQuery(pointerLoop), "DNS compression loop accepted");
        for (auto type : {1, 3, 4}) {
            SocksAddress address{static_cast<std::uint8_t>(type), std::vector<std::byte>(type == 1 ? 4 : type == 4 ? 16 : 11, std::byte{42}), 65535};
            for (auto size : {0u, 1u, 1200u, 4096u, 65400u}) {
                std::vector<std::byte> payload(size);
                for (unsigned i = 0; i < size; ++i) payload[i] = std::byte(i & 255);
                auto wire = encodeSocksDatagram(address, payload);
                check(wire.has_value(), "encode valid payload");
                std::array<std::byte, 262> scatterHeader;
                const auto headerLength = encodeSocksHeader(address, scatterHeader);
                check(headerLength && std::equal(scatterHeader.begin(), scatterHeader.begin() + *headerLength, wire->begin()), "scatter header changed packet envelope");
                auto decoded = decodeSocksDatagram(*wire);
                check(decoded.datagram && decoded.datagram->target == address, "address roundtrip");
                check(std::equal(payload.begin(), payload.end(), decoded.datagram->payload.begin(), decoded.datagram->payload.end()), "opaque payload changed");
                auto fragmented = *wire; fragmented[2] = std::byte{1};
                check(decodeSocksDatagram(fragmented).error == DatagramError::FragmentUnsupported, "SOCKS fragments silently corrupted");
                const auto header = wire->size() - payload.size();
                for (std::size_t n = 0; n < header; ++n)
                    check(!decodeSocksDatagram(std::span(*wire).first(n)).datagram, "truncated header accepted");
            }
        }
        // Parser smoke fuzz: malformed length/ATYP/FRAG must never read out of bounds.
        std::mt19937 random(20261207);
        for (int i = 0; i < 25000; ++i) {
            std::vector<std::byte> data(random() % 280);
            for (auto& byte : data) byte = std::byte(random() & 255);
            (void)decodeSocksDatagram(data);
            (void)isDnsQuery(data);
        }
        std::optional<BufferPool::Lease> survivor;
        {
            BufferPool pool(2, 65536);
            auto first = pool.tryAcquire(); survivor = pool.tryAcquire();
            check(first && survivor && !pool.tryAcquire(), "pool exceeded capacity");
            first.reset(); check(pool.tryAcquire().has_value(), "pool did not recycle lease");
        }
        survivor->bytes()[65535] = std::byte{255}; survivor.reset();
        BoundedQueue<int> queue(2);
        check(queue.tryPush(1) && queue.tryPush(2) && !queue.tryPush(3), "queue exceeded capacity");
        check(queue.tryPop() == 1 && queue.tryPop() == 2 && !queue.tryPop(), "queue ordering");
        BoundedQueue<int> zero(0); check(!zero.tryPush(1), "zero capacity queue");
        BoundedQueue<int> concurrent(127);
        constexpr int producerCount = 4, perProducer = 5000;
        std::vector<std::jthread> producers;
        for (int producer = 0; producer < producerCount; ++producer) {
            producers.emplace_back([&, producer] {
                for (int n = 0; n < perProducer; ++n)
                    while (!concurrent.tryPush(producer * perProducer + n)) std::this_thread::yield();
            });
        }
        std::vector<bool> seen(producerCount * perProducer);
        for (int received = 0; received < producerCount * perProducer;) {
            if (auto value = concurrent.tryPop()) {
                check(*value >= 0 && *value < int(seen.size()) && !seen[*value], "concurrent queue duplicated/corrupted packet");
                seen[*value] = true; ++received;
            } else std::this_thread::yield();
        }
        producers.clear();
        SessionTable sessions(2);
        const auto now = SessionTable::Clock::now();
        SessionKey first{1, 1, {"127.0.0.1", 2000}}, reused{1, 2, {"127.0.0.1", 2000}};
        check(sessions.touch(first, now) && sessions.touch(reused, now), "endpoint generations collided");
        check(!sessions.touch({2, 1, {"::1", 1}}, now), "session capacity exceeded");
        sessions.close(first); check(sessions.size() == 1, "late close removed reused endpoint");
        sessions.touch(reused, now + std::chrono::seconds(50));
        int expired = 0;
        sessions.expire(now + std::chrono::seconds(60), std::chrono::seconds(30), [&](auto&) { ++expired; });
        check(expired == 0, "active UDP session expired");
        sessions.expire(now + std::chrono::seconds(90), std::chrono::seconds(30), [&](auto&) { ++expired; });
        check(expired == 1 && sessions.size() == 0, "idle session not cleaned");
        MtuPolicy mtu;
        check(mtu.payloadLimit() == 1450 && !mtu.accepts(1451), "MTU encapsulation budget");
        mtu.allowIpFragmentation = true;
        check(mtu.accepts(65507) && !mtu.accepts(65508), "UDP maximum size");
        std::cout << "PASS protocol negotiation, opaque UDP/IPv4/IPv6/domain/empty datagrams, malformed frames, 25000 fuzz inputs, bounded buffers, 20000 concurrent queue transfers, generations, expiry, MTU\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << "FAIL " << error.what() << '\n'; return 1; }
}
