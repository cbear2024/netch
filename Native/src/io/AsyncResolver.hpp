#pragma once
#include <boost/asio.hpp>
#ifdef _WIN32
#include <boost/asio/windows/object_handle.hpp>
#include <cstring>
#endif

namespace netch::detail {
namespace asio = boost::asio;
// Windows DNS uses the OS's cancelable asynchronous API, not Asio's blocking
// getaddrinfo worker pool. Teardown never joins a thread stuck in name service.
class AsyncResolver {
public:
    explicit AsyncResolver(asio::any_io_executor executor) : executor_(executor)
#ifndef _WIN32
        , fallback_(executor)
#endif
    {}
    void cancel() {
#ifdef _WIN32
        if (active_ && active_->pending && active_->cancelHandle) cancelFunction()(&active_->cancelHandle);
#else
        fallback_.cancel();
#endif
    }
    asio::awaitable<std::vector<asio::ip::tcp::endpoint>> resolve(const std::string& host, std::uint16_t port) {
        boost::system::error_code error;
        const auto numeric = asio::ip::make_address(host, error);
        if (!error) co_return std::vector<asio::ip::tcp::endpoint>{{numeric, port}};
#ifdef _WIN32
        if (host.empty() || host.size() > 253 || host.find('\0') != std::string::npos)
            throw std::invalid_argument("Invalid DNS name");
        auto request = std::make_shared<Request>(executor_);
        active_ = request;
        struct Guard { AsyncResolver* owner; ~Guard() { owner->active_.reset(); } } guard{this};
        const auto count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, host.data(), int(host.size()), nullptr, 0);
        if (!count) throw std::invalid_argument("Invalid UTF-8 DNS name");
        request->host.resize(count);
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, host.data(), int(host.size()), request->host.data(), count);
        request->hints.ai_family = AF_UNSPEC; request->hints.ai_socktype = SOCK_STREAM; request->hints.ai_protocol = IPPROTO_TCP;
        request->overlapped.hEvent = request->event.native_handle();
        request->timeout.tv_sec = 4;
        // Ensure both completion and cancellation entry points exist before
        // creating an operation whose lifetime depends on them.
        (void)cancelFunction(); (void)resultFunction();
        auto result = GetAddrInfoExW(request->host.c_str(), nullptr, NS_DNS, nullptr, &request->hints,
            &request->results, &request->timeout, &request->overlapped, nullptr, &request->cancelHandle);
        if (result == WSA_IO_PENDING) {
            request->pending = true;
            co_await request->event.async_wait(asio::use_awaitable);
            request->pending = false;
            result = resultFunction()(&request->overlapped);
        }
        if (result) throw boost::system::system_error(boost::system::error_code(result, boost::system::system_category()));
        std::vector<asio::ip::tcp::endpoint> endpoints;
        for (auto* item = request->results; item; item = item->ai_next) {
            if (item->ai_family == AF_INET && item->ai_addrlen >= sizeof(sockaddr_in)) {
                const auto* value = reinterpret_cast<const sockaddr_in*>(item->ai_addr);
                asio::ip::address_v4::bytes_type bytes;
                std::memcpy(bytes.data(), &value->sin_addr, bytes.size());
                endpoints.emplace_back(asio::ip::address_v4(bytes), port);
            } else if (item->ai_family == AF_INET6 && item->ai_addrlen >= sizeof(sockaddr_in6)) {
                const auto* value = reinterpret_cast<const sockaddr_in6*>(item->ai_addr);
                asio::ip::address_v6::bytes_type bytes;
                std::memcpy(bytes.data(), &value->sin6_addr, bytes.size());
                endpoints.emplace_back(asio::ip::address_v6(bytes, value->sin6_scope_id), port);
            }
        }
        if (endpoints.empty()) throw boost::system::system_error(asio::error::host_not_found);
        co_return endpoints;
#else
        const auto results = co_await fallback_.async_resolve(host, std::to_string(port), asio::use_awaitable);
        std::vector<asio::ip::tcp::endpoint> endpoints;
        for (const auto& item : results) endpoints.push_back(item.endpoint());
        co_return endpoints;
#endif
    }
private:
    asio::any_io_executor executor_;
#ifdef _WIN32
    using Cancel = INT (WSAAPI*)(LPHANDLE);
    using Result = INT (WSAAPI*)(LPOVERLAPPED);
    template<class Function> static Function load(const char* name) {
        auto address = GetProcAddress(GetModuleHandleW(L"Ws2_32.dll"), name);
        if (!address) throw std::runtime_error("Windows asynchronous DNS API unavailable");
        Function function; static_assert(sizeof(function) == sizeof(address));
        std::memcpy(&function, &address, sizeof(function)); return function;
    }
    static Cancel cancelFunction() { static const auto function = load<Cancel>("GetAddrInfoExCancel"); return function; }
    static Result resultFunction() { static const auto function = load<Result>("GetAddrInfoExOverlappedResult"); return function; }
    struct Request {
        asio::windows::object_handle event;
        OVERLAPPED overlapped{};
        HANDLE cancelHandle{};
        ADDRINFOEXW hints{};
        PADDRINFOEXW results{};
        timeval timeout{};
        std::wstring host;
        bool pending{};
        explicit Request(asio::any_io_executor executor) : event(executor) {
            const auto handle = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            if (!handle) throw boost::system::system_error(boost::system::error_code(GetLastError(), boost::system::system_category()));
            try { event.assign(handle); } catch (...) { CloseHandle(handle); throw; }
        }
        ~Request() {
            if (pending && cancelHandle) cancelFunction()(&cancelHandle);
            if (results) FreeAddrInfoExW(results);
        }
    };
    std::shared_ptr<Request> active_;
#else
    asio::ip::tcp::resolver fallback_;
#endif
};
}
