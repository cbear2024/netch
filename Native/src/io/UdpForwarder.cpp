#include "netch/UdpForwarder.hpp"
#include "netch/DirectUdp.hpp"
#include "netch/DnsQuery.hpp"
#include <boost/asio.hpp>
#include <boost/circular_buffer.hpp>
#include <array>
#include <atomic>
#include <mutex>
#include <thread>
#include <unordered_map>

namespace netch {
namespace asio = boost::asio;
using Clock = std::chrono::steady_clock;
namespace {
constexpr std::size_t smallPacketLimit = 256;
constexpr unsigned smallPacketStreak = 4;
constexpr auto maxSmallPacketGap = std::chrono::milliseconds(80);
constexpr auto priorityReserveTime = std::chrono::milliseconds(250);
constexpr unsigned maxPriorityBurst = 4;
}
struct UdpForwarder::State {
    struct Slot {
        std::uint64_t id{}, generation{}, connection{};
        bool proxyGame{}, redirectDns{};
        Endpoint local;
        std::atomic<bool> closed{};
        // Ingress lock owns the traffic classifier and queued packet counts.
        Endpoint smallPeer;
        Clock::time_point lastSmall{};
        unsigned smallStreak{}, normalQueued{}, priorityQueued{};
        std::vector<std::byte> options;
        Clock::time_point activity{Clock::now()}, retryAfter{};
        std::shared_ptr<IDatagramTransport> transport; // executor only
    };
    struct Packet {
        Endpoint target;
        std::vector<std::byte> bytes;
        std::array<std::byte, MaxOptions> options;
        std::size_t optionsSize{};
        Packet() { target.address.reserve(64); bytes.reserve(65507); }
    };
    struct Queued {
        std::shared_ptr<Slot> slot;
        Packet* packet{};
        bool dns{}, priority{};
    };
    struct DnsQuery {
        std::weak_ptr<Slot> slot;
        Endpoint original;
        std::vector<std::byte> options;
        std::array<std::byte, 2> originalId;
        Clock::time_point expires;
        std::uint64_t connection{};
    };
    UdpForwarderConfig config;
    Sink sink;
    Sent sent;
    Factory factory;
    asio::io_context io;
    asio::executor_work_guard<asio::io_context::executor_type> work{asio::make_work_guard(io)};
    asio::steady_timer sweepTimer{io};
    std::thread executor;
    std::mutex ingress, delivery, stoppingMutex;
    std::unordered_map<std::uint64_t, std::shared_ptr<Slot>> slots; // ingress lock
    std::unordered_map<std::uint64_t, std::shared_ptr<Slot>> active; // executor only
    std::vector<std::unique_ptr<Packet>> packets;
    std::vector<Packet*> free;
    boost::circular_buffer<Queued> normalQueue, priorityQueue;
    Clock::time_point reserveUntil{};
    unsigned priorityBurst{};
    std::unordered_map<std::uint16_t, DnsQuery> queries;
    std::shared_ptr<IDatagramTransport> dnsTransport;
    Clock::time_point dnsRetry{};
    std::uint64_t nextGeneration{}, dnsConnection{};
    std::uint16_t nextDnsId{};
    std::size_t unansweredDns{};
    std::atomic<bool> accepting{true};
    std::atomic<std::uint64_t> accepted{}, dropped{}, invalid{}, sentBytes{}, receivedBytes{}, failures{};
    std::atomic<std::uint64_t> prioritySent{};

    State(UdpForwarderConfig value, Sink incoming, Sent outgoing, Factory adapter)
        : config(std::move(value)), sink(std::move(incoming)), sent(std::move(outgoing)), factory(std::move(adapter)) {
        if (!config.maxEndpoints || !config.maxConnections || !config.maxPackets || !config.maxDnsQueries ||
            config.maxEndpoints > 16384 || config.maxConnections > 4096 || config.maxPackets > 1024 || config.maxDnsQueries > 4096 ||
            config.idleTimeout <= std::chrono::milliseconds::zero() || config.dnsTimeout <= std::chrono::milliseconds::zero())
            throw std::invalid_argument("Invalid UDP resource limits");
        boost::system::error_code error;
        const auto dns = asio::ip::make_address(config.dns.address, error);
        if (error || dns.is_unspecified() || dns.is_multicast() || !config.dns.port) throw std::invalid_argument("DNS must be numeric unicast");
        config.dns.address = dns.to_string();
        if (!factory) {
            if (config.socks.proxy.address.empty() || !config.socks.proxy.port || config.socks.username.size() > 255 || config.socks.password.size() > 255)
                throw std::invalid_argument("Invalid SOCKS configuration");
            factory = [this](asio::io_context& context, const SessionKey&, IDatagramTransport::Receive receive, Socks5Udp::Status status) {
                return Socks5Udp::create(context, config.socks, std::move(receive), std::move(status));
            };
        }
        slots.reserve(config.maxEndpoints); active.reserve(config.maxConnections); queries.reserve(config.maxDnsQueries);
        packets.reserve(config.maxPackets); free.reserve(config.maxPackets);
        normalQueue.set_capacity(config.maxPackets);
        if (config.prioritizeGameUdp) priorityQueue.set_capacity(config.maxPackets);
        for (std::size_t i = 0; i < config.maxPackets; ++i) {
            packets.push_back(std::make_unique<Packet>()); free.push_back(packets.back().get());
        }
        scheduleSweep();
        executor = std::thread([this] { io.run(); });
    }
    bool open(std::uint64_t id, bool game, bool dns, Endpoint local) {
        std::lock_guard barrier(delivery);
        std::lock_guard lock(ingress);
        if (!accepting || !id) return false;
        auto found = slots.find(id);
        if (found != slots.end()) { found->second->closed = true; slots.erase(found); }
        if (slots.size() >= config.maxEndpoints) { ++dropped; return false; }
        auto slot = std::make_shared<Slot>();
        slot->id = id; slot->generation = ++nextGeneration; slot->proxyGame = game; slot->redirectDns = dns;
        slot->local = std::move(local);
        if (config.prioritizeGameUdp) slot->smallPeer.address.reserve(64);
        slots.emplace(id, std::move(slot));
        return true;
    }
    void close(std::uint64_t id) {
        // Injection and endpoint reuse are ordered, but no socket operation
        // occurs under either lock. Closed transports are canceled by sweep.
        std::lock_guard barrier(delivery);
        std::lock_guard lock(ingress);
        const auto found = slots.find(id);
        if (found != slots.end()) { found->second->closed = true; slots.erase(found); }
    }
    void recycle(Packet* packet) {
        std::lock_guard lock(ingress);
        free.push_back(packet);
    }
    static bool classify(Slot& slot, const Endpoint& target, std::size_t bytes, Clock::time_point now) {
        if (!bytes || bytes > smallPacketLimit) return false;
        if (slot.smallPeer != target || now - slot.lastSmall > maxSmallPacketGap) {
            slot.smallPeer = target;
            slot.smallStreak = 0;
        }
        slot.lastSmall = now;
        if (slot.smallStreak < smallPacketStreak) ++slot.smallStreak;
        return slot.smallStreak == smallPacketStreak;
    }
    Queued dequeue() {
        std::lock_guard lock(ingress);
        // A normal packet cannot pass an earlier priority packet on its socket.
        const bool priority = !priorityQueue.empty() && (normalQueue.empty() ||
            priorityBurst < maxPriorityBurst || normalQueue.front().slot->priorityQueued);
        auto& queue = priority ? priorityQueue : normalQueue;
        auto item = std::move(queue.front());
        queue.pop_front();
        if (priority) {
            --item.slot->priorityQueued;
            if (priorityBurst < maxPriorityBurst) ++priorityBurst;
        } else {
            --item.slot->normalQueued;
            priorityBurst = 0;
        }
        return item;
    }
    void dispatchPacket() {
        const auto [slot, packet, dns, priority] = dequeue();
        auto owner = std::shared_ptr<Packet>(packet, [this](Packet* value) { recycle(value); });
        if (!accepting || slot->closed) { ++dropped; return; }
        auto bytes = std::shared_ptr<const std::vector<std::byte>>(owner, &packet->bytes);
        try {
            if (dns) sendDns(slot, packet, std::move(bytes));
            else sendGame(slot, packet, std::move(bytes), priority);
        } catch (...) {
            ++dropped; ++failures;
            if (dns) { stopDns(); dnsRetry = Clock::now() + config.retryCooldown; }
            else { retire(slot); active.erase(slot->generation); slot->retryAfter = Clock::now() + config.retryCooldown; }
        }
    }
    UdpAdmission submit(std::uint64_t id, Endpoint target, std::span<const std::byte> payload, std::span<const std::byte> options) {
        std::unique_lock lock(ingress, std::try_to_lock);
        if (!lock || !accepting) { ++dropped; return UdpAdmission::Dropped; }
        const auto found = slots.find(id);
        if (found == slots.end() || found->second->closed) { ++dropped; return UdpAdmission::Dropped; }
        const auto slot = found->second;
        const bool dns = target.port == 53 && isDnsQuery(payload);
        if ((dns && !slot->redirectDns) || (!dns && !slot->proxyGame)) return UdpAdmission::Bypass;
        if (!target.port || payload.size() > 65507 || options.size() > MaxOptions || target.address.size() > 64) {
            ++invalid; return UdpAdmission::Dropped;
        }
        bool priority = false;
        if (config.prioritizeGameUdp && !dns) {
            const auto now = Clock::now();
            const bool smallFlow = classify(*slot, target, payload.size(), now);
            // Keep FIFO within a game socket, even when its traffic mix changes.
            priority = smallFlow && !slot->normalQueued;
            if (priority) reserveUntil = now + priorityReserveTime;
            if (!smallFlow && now < reserveUntil && free.size() <= config.maxPackets / 8) {
                ++dropped; return UdpAdmission::Dropped;
            }
        }
        if (free.empty()) { ++dropped; return UdpAdmission::Dropped; }
        auto* packet = free.back(); free.pop_back();
        packet->target = std::move(target);
        packet->bytes.assign(payload.begin(), payload.end());
        std::copy(options.begin(), options.end(), packet->options.begin()); packet->optionsSize = options.size();
        // The caller's buffer and NF options are never borrowed after return.
        // Only this bounded pool can generate packet work in the executor.
        try {
            asio::post(io, [this] { dispatchPacket(); });
        } catch (...) { free.push_back(packet); ++dropped; return UdpAdmission::Dropped; }
        auto& queue = priority ? priorityQueue : normalQueue;
        queue.push_back({slot, packet, dns, priority});
        ++(priority ? slot->priorityQueued : slot->normalQueued);
        ++accepted;
        return UdpAdmission::Queued;
    }
    bool inject(const std::shared_ptr<Slot>& slot, const Endpoint& source, std::span<const std::byte> bytes, std::span<const std::byte> options) {
        std::lock_guard barrier(delivery);
        if (!accepting || slot->closed) return false;
        const bool delivered = sink && sink(slot->id, source, bytes, options);
        if (delivered) { receivedBytes += bytes.size(); slot->activity = Clock::now(); }
        return delivered;
    }
    void sentPacket(std::size_t count, std::error_code error) {
        if (error) { ++dropped; return; }
        sentBytes += count;
        if (sent) sent(count);
    }
    void retire(const std::shared_ptr<Slot>& slot) {
        ++slot->connection;
        if (slot->transport) slot->transport->stop({});
        slot->transport.reset(); // RAII schedules cancellation on its strand.
    }
    void stopDns() {
        ++dnsConnection;
        if (dnsTransport) dnsTransport->stop({});
        dnsTransport.reset(); queries.clear();
    }
    void sendGame(const std::shared_ptr<Slot>& slot, Packet* packet, std::shared_ptr<const std::vector<std::byte>> bytes, bool priority) {
        const auto now = Clock::now();
        if (!slot->transport) {
            if (now < slot->retryAfter || (active.size() >= config.maxConnections && !active.contains(slot->generation))) { ++dropped; return; }
            active[slot->generation] = slot;
            const auto connection = ++slot->connection;
            const std::weak_ptr<Slot> weak = slot;
            slot->transport = factory(io, SessionKey{slot->id, slot->generation, slot->local},
                [this, weak, connection](Endpoint peer, std::span<const std::byte> payload) {
                    auto current = weak.lock();
                    if (current && current->connection == connection) inject(current, peer, payload, current->options);
                }, [this, weak, connection](std::error_code error) {
                    auto current = weak.lock();
                    if (!error || !current || current->connection != connection) return;
                    ++failures; retire(current); current->retryAfter = Clock::now() + config.retryCooldown;
                    active.erase(current->generation);
                });
        }
        slot->activity = now;
        if (slot->options.empty()) slot->options.assign(packet->options.begin(), packet->options.begin() + packet->optionsSize);
        const auto count = bytes->size();
        if (!slot->transport->trySend(packet->target, std::move(bytes), [this, count, priority](std::error_code error) {
            sentPacket(count, error);
            if (priority && !error) ++prioritySent;
        })) ++dropped;
    }
    bool ensureDns() {
        if (dnsTransport) return true;
        if (Clock::now() < dnsRetry) return false;
        const auto connection = ++dnsConnection;
        if (config.proxyDns) {
            dnsTransport = factory(io, SessionKey{0, connection, {}},
                [this, connection](Endpoint source, std::span<const std::byte> payload) { receiveDns(connection, source, payload); },
                [this, connection](std::error_code error) {
                    if (!error || connection != dnsConnection) return;
                    ++failures; stopDns(); dnsRetry = Clock::now() + config.retryCooldown;
                });
        } else {
            const auto host = config.dns.address.find(':') == std::string::npos ? "0.0.0.0" : "::";
            dnsTransport = DirectUdp::bind(io, {host, 0},
                [this, connection](Endpoint source, std::span<const std::byte> payload) { receiveDns(connection, source, payload); });
        }
        return true;
    }
    void sendDns(const std::shared_ptr<Slot>& slot, Packet* packet, std::shared_ptr<const std::vector<std::byte>> bytes) {
        if (bytes->size() < 12) { ++invalid; return; }
        if (queries.size() >= config.maxDnsQueries || !ensureDns()) { ++dropped; return; }
        std::uint16_t id;
        do { id = nextDnsId++; } while (queries.contains(id));
        DnsQuery query{slot, packet->target, {packet->options.begin(), packet->options.begin() + packet->optionsSize},
            {packet->bytes[0], packet->bytes[1]}, Clock::now() + config.dnsTimeout, dnsConnection};
        packet->bytes[0] = std::byte(id >> 8); packet->bytes[1] = std::byte(id & 255);
        queries.emplace(id, std::move(query));
        const auto count = bytes->size(), connection = dnsConnection;
        if (!dnsTransport->trySend(config.dns, std::move(bytes), [this, id, count, connection](std::error_code error) {
            sentPacket(count, error);
            if (error && connection == dnsConnection) queries.erase(id);
        })) { queries.erase(id); ++dropped; }
    }
    void receiveDns(std::uint64_t connection, const Endpoint& source, std::span<const std::byte> payload) {
        if (connection != dnsConnection || source != config.dns || payload.size() < 12 || (payload[2] & std::byte{0x80}) == std::byte{0}) return;
        const auto id = static_cast<std::uint16_t>((std::to_integer<unsigned>(payload[0]) << 8) | std::to_integer<unsigned>(payload[1]));
        const auto found = queries.find(id);
        if (found == queries.end()) return;
        auto query = std::move(found->second); queries.erase(found);
        unansweredDns = 0;
        auto slot = query.slot.lock();
        if (!slot || slot->closed || query.expires <= Clock::now()) return;
        std::vector<std::byte> answer(payload.begin(), payload.end());
        answer[0] = query.originalId[0]; answer[1] = query.originalId[1];
        inject(slot, query.original, answer, query.options);
    }
    void scheduleSweep() {
        sweepTimer.expires_after(std::chrono::milliseconds(100));
        sweepTimer.async_wait([this](boost::system::error_code error) {
            if (error || !accepting) return;
            const auto now = Clock::now();
            for (auto it = active.begin(); it != active.end();) {
                const auto& slot = it->second;
                if (slot->closed || now - slot->activity >= config.idleTimeout) { retire(slot); it = active.erase(it); }
                else ++it;
            }
            for (auto it = queries.begin(); it != queries.end();) {
                const auto slot = it->second.slot.lock();
                if (it->second.expires <= now || !slot || slot->closed) {
                    if (it->second.expires <= now && slot && !slot->closed) ++unansweredDns;
                    it = queries.erase(it);
                }
                else ++it;
            }
            if (unansweredDns >= 3) {
                ++failures; stopDns();
                unansweredDns = 0; dnsRetry = now + config.retryCooldown;
            }
            scheduleSweep();
        });
    }
    void stop() {
        std::lock_guard serial(stoppingMutex);
        if (!executor.joinable()) return;
        {
            std::lock_guard barrier(delivery);
            std::lock_guard lock(ingress);
            accepting = false;
            for (const auto& [id, slot] : slots) { (void)id; slot->closed = true; }
            slots.clear();
        }
        asio::post(io, [this] {
            sweepTimer.cancel();
            for (const auto& [generation, slot] : active) { (void)generation; retire(slot); }
            active.clear(); stopDns(); work.reset();
        });
        executor.join();
    }
};
UdpForwarder::UdpForwarder(UdpForwarderConfig config, Sink sink, Sent sent, Factory factory)
    : state_(std::make_unique<State>(std::move(config), std::move(sink), std::move(sent), std::move(factory))) {}
UdpForwarder::~UdpForwarder() { stop(); }
bool UdpForwarder::open(std::uint64_t id, bool game, bool dns, Endpoint local) { return state_->open(id, game, dns, std::move(local)); }
void UdpForwarder::close(std::uint64_t id) { state_->close(id); }
UdpAdmission UdpForwarder::submit(std::uint64_t id, Endpoint target, std::span<const std::byte> bytes, std::span<const std::byte> options) {
    return state_->submit(id, std::move(target), bytes, options);
}
void UdpForwarder::stop() { state_->stop(); }
UdpForwarderStats UdpForwarder::stats() const {
    return {state_->accepted, state_->dropped, state_->invalid, state_->sentBytes, state_->receivedBytes,
        state_->failures, state_->prioritySent};
}
}
