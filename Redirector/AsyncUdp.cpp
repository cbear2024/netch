#include "AsyncUdp.h"
#include "netch/UdpForwarder.hpp"
#include <cstring>

extern wstring tgtHost;
extern wstring tgtPort;
extern string tgtUsername;
extern string tgtPassword;
extern string dnsHost;
extern USHORT dnsPort;
extern bool dnsProx;
extern bool prioritizeGameUdp;
extern atomic_ullong UP;
extern atomic_ullong DL;

namespace {
// Init/free are serialized by Redirector's lifecycle lock. Driver callbacks are
// drained by nf_free only AFTER this engine's sink barrier and I/O are closed.
std::unique_ptr<netch::UdpForwarder> engine;
netch::Endpoint endpoint(const unsigned char* source) {
    unsigned short family{};
    std::memcpy(&family, source, sizeof(family));
    char text[INET6_ADDRSTRLEN]{};
    if (family == AF_INET) {
        SOCKADDR_IN v4{}; std::memcpy(&v4, source, sizeof(v4));
        if (!inet_ntop(AF_INET, &v4.sin_addr, text, sizeof(text))) return {};
        return {text, ntohs(v4.sin_port)};
    }
    if (family == AF_INET6) {
        SOCKADDR_IN6 v6{}; std::memcpy(&v6, source, sizeof(v6));
        if (!inet_ntop(AF_INET6, &v6.sin6_addr, text, sizeof(text))) return {};
        // Preserve a scoped IPv6 peer, including link-local targets.
        std::string host(text);
        if (v6.sin6_scope_id) host += "%" + std::to_string(v6.sin6_scope_id);
        return {std::move(host), ntohs(v6.sin6_port)};
    }
    return {};
}
bool inject(std::uint64_t id, const netch::Endpoint& peer, std::span<const std::byte> bytes, std::span<const std::byte> metadata) {
    if (metadata.size() < sizeof(NF_UDP_OPTIONS)) return false;
    SOCKADDR_IN6 target{};
    auto* v4 = reinterpret_cast<SOCKADDR_IN*>(&target);
    if (inet_pton(AF_INET, peer.address.c_str(), &v4->sin_addr) == 1) {
        v4->sin_family = AF_INET; v4->sin_port = htons(peer.port);
    } else {
        // SOCKS5 has no zone identifier in its IPv6 address field.
        if (inet_pton(AF_INET6, peer.address.c_str(), &target.sin6_addr) != 1) return false;
        target.sin6_family = AF_INET6; target.sin6_port = htons(peer.port);
    }
    const auto result = nf_udpPostReceive(id, reinterpret_cast<const unsigned char*>(&target),
        reinterpret_cast<const char*>(bytes.data()), static_cast<int>(bytes.size()),
        reinterpret_cast<PNF_UDP_OPTIONS>(const_cast<std::byte*>(metadata.data())));
    if (result != NF_STATUS_SUCCESS) return false;
    DL += bytes.size();
    return true;
}
}
bool AsyncUdp::INIT() {
    FREE();
    try {
        netch::UdpForwarderConfig config;
        const auto port = std::stoul(tgtPort);
        if (!port || port > 65535) return false;
        // NFController resolves this address before configuring the redirector.
        config.socks.proxy = {std::string(tgtHost.begin(), tgtHost.end()), static_cast<std::uint16_t>(port)};
        config.socks.username = tgtUsername; config.socks.password = tgtPassword;
        config.dns = {dnsHost, dnsPort}; config.proxyDns = dnsProx;
        config.prioritizeGameUdp = prioritizeGameUdp;
        engine = std::make_unique<netch::UdpForwarder>(std::move(config), inject,
            [](std::size_t count) { UP += count; });
        return true;
    } catch (const std::exception& error) {
        printf("[Redirector][AsyncUdp] Initialization failed: %s\n", error.what());
        return false;
    }
}
void AsyncUdp::FREE() {
    // Keep the object allocated while nfapi may still dispatch driver callbacks.
    // submit/open/close see accepting=false after stop. INIT replaces it only
    // after the previous nf_free has drained those callbacks.
    if (engine) engine->stop();
}
void AsyncUdp::RELEASE() { engine.reset(); }
bool AsyncUdp::Open(ENDPOINT_ID id, bool game, bool dns, const unsigned char* local) {
    try { return engine && engine->open(id, game, dns, endpoint(local)); }
    catch (...) { return false; }
}
void AsyncUdp::Close(ENDPOINT_ID id) { if (engine) engine->close(id); }
bool AsyncUdp::Send(ENDPOINT_ID id, const unsigned char* target, const char* payload, int length, PNF_UDP_OPTIONS options) {
    if (!engine || !target || length < 0 || (length && !payload) || !options || options->optionsLength < 0 || options->optionsLength > 4096) return true;
    try {
        const auto peer = endpoint(target);
        if (peer.address.empty()) return true;
        const auto optionsSize = (std::max)(sizeof(NF_UDP_OPTIONS), offsetof(NF_UDP_OPTIONS, options) + static_cast<std::size_t>(options->optionsLength));
        return engine->submit(id, peer,
            {reinterpret_cast<const std::byte*>(payload), static_cast<std::size_t>(length)},
            {reinterpret_cast<const std::byte*>(options), optionsSize}) != netch::UdpAdmission::Bypass;
    } catch (...) { return true; }
}
ULONG64 AsyncUdp::Dropped() {
    if (!engine) return 0;
    const auto stats = engine->stats();
    return stats.dropped + stats.invalid;
}
ULONG64 AsyncUdp::PrioritySent() { return engine ? engine->stats().prioritySent : 0; }
