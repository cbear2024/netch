#include "TCPHandler.h"
#include "netch/TcpForwarder.hpp"

extern wstring tgtHost;
extern wstring tgtPort;
extern string tgtUsername;
extern string tgtPassword;
extern atomic_ullong UP;
extern atomic_ullong DL;
atomic<USHORT> tcpListen{0};
namespace { std::unique_ptr<netch::TcpForwarder> relay; }

bool TCPHandler::INIT()
{
    FREE(); RELEASE();
    try
    {
        netch::Socks5UdpConfig config;
        const auto port = std::stoul(tgtPort);
        if (!port || port > 65535) return false;
        config.proxy = {std::string(tgtHost.begin(), tgtHost.end()), static_cast<std::uint16_t>(port)};
        config.username = tgtUsername; config.password = tgtPassword;
        relay = std::make_unique<netch::TcpForwarder>(std::move(config), [](std::size_t count, bool upload) {
            if (upload) UP += count; else DL += count;
        });
        tcpListen = htons(relay->port());
        return true;
    }
    catch (const std::exception& error)
    {
        printf("[Redirector][TCPHandler] Initialization failed: %s\n", error.what());
        return false;
    }
}
void TCPHandler::FREE() { tcpListen = 0; if (relay) relay->stop(); }
void TCPHandler::RELEASE() { relay.reset(); }
bool TCPHandler::CreateHandler(ENDPOINT_ID id, SOCKADDR_IN6 client, SOCKADDR_IN6 remote)
{
    if (!relay) return false;
    char text[INET6_ADDRSTRLEN]{};
    const auto* v4 = reinterpret_cast<const SOCKADDR_IN*>(&remote);
    const bool ipv6 = client.sin6_family == AF_INET6;
    const auto localPort = ipv6 ? ntohs(client.sin6_port) : ntohs(reinterpret_cast<const SOCKADDR_IN*>(&client)->sin_port);
    netch::Endpoint target;
    if (remote.sin6_family == AF_INET)
    {
        if (!inet_ntop(AF_INET, &v4->sin_addr, text, sizeof(text))) return false;
        target = {text, ntohs(v4->sin_port)};
    }
    else if (remote.sin6_family == AF_INET6)
    {
        if (!inet_ntop(AF_INET6, &remote.sin6_addr, text, sizeof(text))) return false;
        target = {text, ntohs(remote.sin6_port)};
    }
    else return false;
    try { return relay->map(id, ipv6, localPort, std::move(target)); }
    catch (...) { return false; }
}
void TCPHandler::DeleteHandler(ENDPOINT_ID id) { if (relay) relay->unmap(id); }
