#include "Based.h"
#include "EventHandler.h"
#include "IPEventHandler.h"
#include <boost/asio.hpp>
#include <stdexcept>
#include <condition_variable>

extern "C" {
BOOL __cdecl aio_init();
void __cdecl aio_free();
BOOL __cdecl aio_dial(int, LPWSTR);
ULONG __cdecl aio_getAbiVersion();
ULONG64 __cdecl aio_getUP();
ULONG64 __cdecl aio_getDL();
}
extern DWORD CurrentID;
extern atomic<USHORT> tcpListen;
namespace {
NF_EventHandler* callbacks{};
bool failInit{}, live{};
int failRule{}, ruleCount{}, freed{}, sentDirect{}, ipSent{}, ipReceived{}, afterFree{};
void check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
struct Received {
    ENDPOINT_ID id;
    std::array<unsigned char, NF_MAX_ADDRESS_LENGTH> target;
    std::vector<char> bytes, options;
};
std::mutex receivedLock;
std::condition_variable receivedChanged;
std::vector<Received> received;
}
// Static API replacement: no nfapi.dll is linked or loaded, no driver is used.
NF_STATUS NFAPI_CC nf_init(const char*, NF_EventHandler* handler) { callbacks = handler; live = true; return failInit ? NF_STATUS_FAIL : NF_STATUS_SUCCESS; }
void NFAPI_CC nf_free() {
    check(tcpListen == 0, "driver freed before TCP ingress stopped");
    NF_UDP_CONN_INFO info{};
    if (callbacks) callbacks->udpClosed(1, &info);
    live = false; callbacks = nullptr; ++freed;
}
NF_STATUS NFAPI_CC nf_deleteRules() { return NF_STATUS_SUCCESS; }
NF_STATUS NFAPI_CC nf_addRule(PNF_RULE, int) { return ++ruleCount == failRule ? NF_STATUS_FAIL : NF_STATUS_SUCCESS; }
void NFAPI_CC nf_adjustProcessPriviledges() {}
NF_STATUS NFAPI_CC nf_registerDriver(const char*) { return NF_STATUS_SUCCESS; }
NF_STATUS NFAPI_CC nf_unRegisterDriver(const char*) { return NF_STATUS_SUCCESS; }
void NFAPI_CC nf_setIPEventHandler(NF_IPEventHandler*) {}
BOOL NFAPI_CC nf_getProcessNameW(DWORD, wchar_t* name, DWORD size) { wcsncpy_s(name, size, L"C:\\Games\\test.exe", _TRUNCATE); return TRUE; }
BOOL NFAPI_CC nf_getProcessNameFromKernel(DWORD id, wchar_t* name, DWORD size) { return nf_getProcessNameW(id, name, size); }
NF_STATUS NFAPI_CC nf_tcpDisableFiltering(ENDPOINT_ID) { return NF_STATUS_SUCCESS; }
NF_STATUS NFAPI_CC nf_udpDisableFiltering(ENDPOINT_ID) { return NF_STATUS_SUCCESS; }
NF_STATUS NFAPI_CC nf_tcpPostSend(ENDPOINT_ID, const char*, int) { if (!live) ++afterFree; return NF_STATUS_SUCCESS; }
NF_STATUS NFAPI_CC nf_tcpPostReceive(ENDPOINT_ID, const char*, int) { if (!live) ++afterFree; return NF_STATUS_SUCCESS; }
NF_STATUS NFAPI_CC nf_udpPostSend(ENDPOINT_ID, const unsigned char*, const char*, int, PNF_UDP_OPTIONS) { if (!live) ++afterFree; ++sentDirect; return NF_STATUS_SUCCESS; }
NF_STATUS NFAPI_CC nf_udpPostReceive(ENDPOINT_ID id, const unsigned char* target, const char* bytes, int count, PNF_UDP_OPTIONS options) {
    if (!live) ++afterFree;
    Received result{id, {}, {bytes, bytes + count}, {}};
    std::memcpy(result.target.data(), target, NF_MAX_ADDRESS_LENGTH);
    const auto size = (std::max)(sizeof(NF_UDP_OPTIONS), offsetof(NF_UDP_OPTIONS, options) + std::size_t(options->optionsLength));
    result.options.assign(reinterpret_cast<char*>(options), reinterpret_cast<char*>(options) + size);
    { std::lock_guard lock(receivedLock); received.push_back(std::move(result)); }
    receivedChanged.notify_all();
    return NF_STATUS_SUCCESS;
}
NF_STATUS NFAPI_CC nf_ipPostSend(const char*, int, PNF_IP_PACKET_OPTIONS) { ++ipSent; return NF_STATUS_SUCCESS; }
NF_STATUS NFAPI_CC nf_ipPostReceive(const char*, int, PNF_IP_PACKET_OPTIONS) { ++ipReceived; return NF_STATUS_SUCCESS; }

void realBridge(boost::asio::io_context& io, const char* port, const char* username, const char* password) {
    using boost::asio::ip::udp;
    auto dial = [](int name, const std::wstring& value) { return aio_dial(name, const_cast<wchar_t*>(value.c_str())); };
    udp::socket echo(io, {boost::asio::ip::address_v4::loopback(), 0}); echo.non_blocking(true);
    check(dial(AIO_TGTPORT, std::wstring(port, port + strlen(port))), "real proxy port");
    check(dial(AIO_TGTUSER, std::wstring(username, username + strlen(username))), "real proxy username");
    check(dial(AIO_TGTPASS, std::wstring(password, password + strlen(password))), "real proxy password");
    check(dial(AIO_DNSHOST, L"127.0.0.1") && dial(AIO_DNSPORT, std::to_wstring(echo.local_endpoint().port())), "DNS relay target");
    failInit = false; failRule = 0; ruleCount = 0;
    check(aio_init(), "real bridge initialize"); CurrentID = 0;
    NF_UDP_CONN_INFO info{}; info.processId = GetCurrentProcessId(); info.ip_family = AF_INET;
    auto* local = reinterpret_cast<SOCKADDR_IN*>(info.localAddress);
    local->sin_family = AF_INET; local->sin_port = htons(30001); local->sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    callbacks->udpCreated(101, &info); callbacks->udpCreated(102, &info);
    SOCKADDR_IN6 remote{};
    auto* target = reinterpret_cast<SOCKADDR_IN*>(&remote);
    target->sin_family = AF_INET; target->sin_addr.s_addr = htonl(INADDR_LOOPBACK); target->sin_port = htons(echo.local_endpoint().port());
    std::vector<char> options(offsetof(NF_UDP_OPTIONS, options) + 4);
    auto* metadata = reinterpret_cast<PNF_UDP_OPTIONS>(options.data());
    metadata->flags = 0x12345678; metadata->optionsLength = 4; std::memcpy(metadata->options, "test", 4);
    const auto originalOptions = options;
    const std::array<char, 3> opaque{0, 1, char(255)};
    callbacks->udpSend(101, reinterpret_cast<unsigned char*>(&remote), opaque.data(), int(opaque.size()), metadata);
    std::fill(options.begin(), options.end(), char(0xee)); // Caller storage dies immediately after callback.
    auto roundtrip = [&](bool dns) {
        std::array<char, 65536> packet;
        udp::endpoint peer;
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        for (;;) {
            boost::system::error_code error;
            const auto size = echo.receive_from(boost::asio::buffer(packet), peer, 0, error);
            if (!error) {
                if (dns) { check(size >= 12, "truncated proxied DNS"); packet[2] |= char(0x80); }
                else check(size == opaque.size() && std::equal(opaque.begin(), opaque.end(), packet.begin()), "driver-origin UDP changed");
                echo.send_to(boost::asio::buffer(packet.data(), size), peer); return;
            }
            check(error == boost::asio::error::would_block || error == boost::asio::error::try_again, "echo receive failed");
            check(std::chrono::steady_clock::now() < end, "driver-origin packet did not reach real core");
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    };
    roundtrip(false);
    { std::unique_lock lock(receivedLock); check(receivedChanged.wait_for(lock, std::chrono::seconds(3), [] { return received.size() == 1; }), "real driver sink timed out"); }
    check(received[0].id == 101 && received[0].options == originalOptions && received[0].bytes == std::vector<char>(opaque.begin(), opaque.end()), "NF flexible options or UDP payload changed");
    options = originalOptions; metadata = reinterpret_cast<PNF_UDP_OPTIONS>(options.data());
    std::array<char, 19> query{}; query[0] = 0x12; query[1] = 0x34; query[5] = 1;
    query[12] = 1; query[13] = 'a'; query[16] = 1; query[18] = 1;
    inet_pton(AF_INET, "8.8.8.8", &target->sin_addr); target->sin_port = htons(53);
    for (auto id : {101, 102}) callbacks->udpSend(id, reinterpret_cast<unsigned char*>(&remote), query.data(), int(query.size()), metadata);
    roundtrip(true); roundtrip(true);
    { std::unique_lock lock(receivedLock); check(receivedChanged.wait_for(lock, std::chrono::seconds(3), [] { return received.size() == 3; }), "DNS sink timed out"); }
    for (std::size_t n = 1; n < received.size(); ++n) {
        const auto* source = reinterpret_cast<const SOCKADDR_IN*>(received[n].target.data());
        check(received[n].bytes[0] == 0x12 && received[n].bytes[1] == 0x34 && received[n].options == originalOptions && source->sin_port == htons(53), "NF DNS ID/options/original source changed");
    }
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(1);
    while ((aio_getUP() != 41 || aio_getDL() != 41) && std::chrono::steady_clock::now() < until) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    check(aio_getUP() == 41 && aio_getDL() == 41, "real Redirector traffic counters incorrect");
    aio_free(); check(afterFree == 0, "post-free real driver injection");
    std::cout << "PASS original Redirector UDP callbacks -> native IOCP -> real sing-box -> NF sink, copied flexible options, shared DNS and byte counters\n";
}
int main(int argc, char** argv) {
    try {
        boost::asio::io_context io;
        boost::asio::ip::tcp::acceptor blackhole(io, {boost::asio::ip::address_v4::loopback(), 0});
        auto dial = [](int name, const std::wstring& value) { return aio_dial(name, const_cast<wchar_t*>(value.c_str())); };
        check(dial(AIO_TGTHOST, L"127.0.0.1"), "set proxy host");
        check(dial(AIO_TGTPORT, std::to_wstring(blackhole.local_endpoint().port())), "set proxy port");
        check(dial(AIO_ADDNAME, L".*"), "set game rule");
        check(aio_getAbiVersion() == 0x00020000, "ABI version mismatch");
        check(aio_init(), "initialize redirector");
        check(!dial(AIO_TGTPORT, L"1"), "active configuration mutated");
        CurrentID = 0; // Test process intentionally represents the selected game.
        NF_UDP_CONN_INFO info{}; info.processId = GetCurrentProcessId(); info.ip_family = AF_INET;
        auto* local = reinterpret_cast<SOCKADDR_IN*>(info.localAddress);
        local->sin_family = AF_INET; local->sin_addr.s_addr = htonl(INADDR_LOOPBACK); local->sin_port = htons(30001);
        callbacks->udpCreated(1, &info);
        for (const bool ipv6 : {false, true}) {
            NF_TCP_CONN_INFO connection{};
            connection.processId = GetCurrentProcessId(); connection.ip_family = ipv6 ? AF_INET6 : AF_INET;
            SOCKADDR_IN6 source{}, destination{};
            if (ipv6) {
                IN6ADDR_SETLOOPBACK(&source); source.sin6_port = htons(30002);
                destination = source; destination.sin6_port = htons(40000);
            } else {
                auto* source4 = reinterpret_cast<SOCKADDR_IN*>(&source);
                source4->sin_family = AF_INET; source4->sin_port = htons(30002); source4->sin_addr.s_addr = htonl(INADDR_LOOPBACK);
                destination = source; reinterpret_cast<SOCKADDR_IN*>(&destination)->sin_port = htons(40000);
            }
            std::memcpy(connection.localAddress, &source, sizeof(source)); std::memcpy(connection.remoteAddress, &destination, sizeof(destination));
            callbacks->tcpConnectRequest(99, &connection);
            std::memcpy(&destination, connection.remoteAddress, sizeof(destination));
            if (connection.filteringFlag == NF_BLOCK || (ipv6 ? destination.sin6_port : reinterpret_cast<SOCKADDR_IN*>(&destination)->sin_port) != tcpListen)
                std::cerr << "TCP callback diagnostics: ipv6=" << ipv6 << " flags=" << connection.filteringFlag << " family=" << destination.sin6_family
                    << " port=" << (ipv6 ? destination.sin6_port : reinterpret_cast<SOCKADDR_IN*>(&destination)->sin_port) << " listener=" << tcpListen.load() << '\n';
            check(connection.filteringFlag != NF_BLOCK && (ipv6 ? destination.sin6_port : reinterpret_cast<SOCKADDR_IN*>(&destination)->sin_port) == tcpListen,
                "packed TCP connect address was not redirected to loopback");
            callbacks->tcpClosed(99, &connection);
        }
        SOCKADDR_IN target{}; target.sin_family = AF_INET; target.sin_addr.s_addr = htonl(INADDR_LOOPBACK); target.sin_port = htons(40000);
        std::array<char, 5> bytes{0, 1, 2, 3, 4}; NF_UDP_OPTIONS options{};
        const auto started = std::chrono::steady_clock::now();
        callbacks->udpSend(1, reinterpret_cast<const unsigned char*>(&target), bytes.data(), int(bytes.size()), &options);
        check(std::chrono::steady_clock::now() - started < std::chrono::milliseconds(250), "UDP driver callback waited for SOCKS handshake");
        check(sentDirect == 0, "selected UDP leaked directly during stalled handshake");
        // Ensure the asynchronous association is actually connected and waiting
        // for a method response before exercising cancellation.
        blackhole.non_blocking(true);
        boost::asio::ip::tcp::socket stalled(io);
        const auto connectDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        for (;;) {
            boost::system::error_code error;
            blackhole.accept(stalled, error);
            if (!error) break;
            check(error == boost::asio::error::would_block || error == boost::asio::error::try_again, "blackhole accept failed");
            check(std::chrono::steady_clock::now() < connectDeadline, "association never connected");
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        NF_IP_PACKET_OPTIONS ipOptions{};
        ipSend(bytes.data(), int(bytes.size()), &ipOptions);
        check(ipSent == 1 && ipReceived == 0, "fabricated ICMP response");
        const auto stopStarted = std::chrono::steady_clock::now();
        aio_free();
        check(std::chrono::steady_clock::now() - stopStarted < std::chrono::seconds(2), "stop waited for stalled handshake");
        check(afterFree == 0, "injection followed driver teardown");
        const auto firstFreed = freed; aio_free(); check(freed == firstFreed, "stop not idempotent");
        DWORD baseline = 0; GetProcessHandleCount(GetCurrentProcess(), &baseline);
        for (int iteration = 0; iteration < 40; ++iteration) {
            failInit = iteration % 3 == 0;
            failRule = iteration % 3 == 1 ? 3 : 0; ruleCount = 0;
            const auto result = aio_init();
            check(bool(result) == (!failInit && !failRule), "initialization failure not rolled back");
            aio_free(); aio_free();
        }
        DWORD handles = 0; GetProcessHandleCount(GetCurrentProcess(), &handles);
        check(handles <= baseline + 4, "handles grew across initialization/rollback cycles");
        check(afterFree == 0 && tcpListen == 0, "teardown left driver activity or listener");
        std::cout << "PASS real Redirector callbacks without driver: nonblocking UDP, fail-closed, no fake ICMP, stalled-handshake stop, 40 rollback/restart cycles, handles\n";
        if (argc == 4) realBridge(io, argv[1], argv[2], argv[3]);
        return 0;
    } catch (const std::exception& error) { aio_free(); std::cerr << "FAIL " << error.what() << '\n'; return 1; }
}
