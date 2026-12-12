#include "netch/DirectUdp.hpp"
#include <boost/asio.hpp>
#include <atomic>
#include <array>
#include <deque>

namespace netch {
namespace asio = boost::asio;
using boost::asio::ip::udp;
namespace {
std::error_code error(const boost::system::error_code& code) {
    if (code == asio::error::operation_aborted) return std::make_error_code(std::errc::operation_canceled);
    return static_cast<std::error_code>(code);
}
}
// Async handlers own only State, never the public handle. Dropping the last
// public handle therefore initiates cancellation instead of leaking a self-owned
// perpetual receive operation.
struct DirectUdp::State : std::enable_shared_from_this<State> {
    struct Pending {
        udp::endpoint peer;
        std::shared_ptr<const std::vector<std::byte>> bytes;
        Completion completion;
    };
    State(asio::io_context&, Endpoint, Receive, std::size_t, std::size_t);
    bool trySend(Endpoint, std::shared_ptr<const std::vector<std::byte>>, Completion);
    void stop(Completion);
    void receiveNext();
    void sendNext();
    void finishStop();
    void release(const Pending&, std::error_code);
    asio::strand<asio::io_context::executor_type> strand_;
    udp::socket socket_;
    udp::endpoint peer_;
    Endpoint local_;
    Receive receive_;
    std::array<std::byte, 65536> receiveBuffer_{};
    std::deque<Pending> queue_;
    std::vector<Completion> stopped_;
    const std::size_t maxPending_, maxBytes_;
    std::atomic<std::size_t> pending_{}, pendingBytes_{};
    std::atomic<bool> stopping_{};
    bool sending_{}, receiving_{};
};
DirectUdp::State::State(asio::io_context& io, Endpoint local, Receive receive, std::size_t count, std::size_t bytes)
    : strand_(asio::make_strand(io)), socket_(strand_), receive_(std::move(receive)), maxPending_(count), maxBytes_(bytes) {
    const udp::endpoint endpoint(asio::ip::make_address(local.address), local.port);
    socket_.open(endpoint.protocol());
    if (endpoint.address().is_v6()) socket_.set_option(asio::ip::v6_only(true));
    // No reuse_address: failure to preserve an occupied port must be observable.
    socket_.bind(endpoint);
    const auto bound = socket_.local_endpoint();
    local_ = {bound.address().to_string(), bound.port()};
}
std::shared_ptr<DirectUdp> DirectUdp::bind(asio::io_context& io, Endpoint local, Receive receive,
    std::size_t count, std::size_t bytes) {
    auto state = std::make_shared<State>(io, std::move(local), std::move(receive), count, bytes);
    asio::post(state->strand_, [state] { state->receiveNext(); });
    return std::shared_ptr<DirectUdp>(new DirectUdp(std::move(state)));
}
DirectUdp::~DirectUdp() { state_->stop({}); }
Endpoint DirectUdp::localEndpoint() const { return state_->local_; }
bool DirectUdp::trySend(Endpoint target, std::shared_ptr<const std::vector<std::byte>> bytes, Completion complete) {
    return state_->trySend(std::move(target), std::move(bytes), std::move(complete));
}
void DirectUdp::stop(Completion complete) { state_->stop(std::move(complete)); }
bool DirectUdp::State::trySend(Endpoint target, std::shared_ptr<const std::vector<std::byte>> bytes, Completion complete) {
    if (!bytes || !target.port || stopping_.load()) return false;
    boost::system::error_code code;
    const auto address = asio::ip::make_address(target.address, code); // Numeric addresses; DNS belongs off ingress.
    if (code || address.is_multicast() || address.is_unspecified() ||
        address.is_v6() != (local_.address.find(':') != std::string::npos) ||
        bytes->size() > (address.is_v6() ? 65527u : 65507u)) return false;
    auto count = pending_.load();
    do { if (count >= maxPending_) return false; }
    while (!pending_.compare_exchange_weak(count, count + 1));
    auto used = pendingBytes_.load();
    do {
        if (bytes->size() > maxBytes_ || used > maxBytes_ - bytes->size()) { --pending_; return false; }
    } while (!pendingBytes_.compare_exchange_weak(used, used + bytes->size()));
    const auto size = bytes->size();
    try {
        asio::post(strand_, [self = shared_from_this(), item = Pending{{address, target.port}, std::move(bytes), std::move(complete)}]() mutable {
            if (self->stopping_) {
                self->release(item, std::make_error_code(std::errc::operation_canceled));
                self->finishStop();
            } else {
                self->queue_.push_back(std::move(item));
                if (!self->sending_) self->sendNext();
            }
        });
    } catch (...) { pendingBytes_ -= size; --pending_; return false; }
    return true;
}
void DirectUdp::State::release(const Pending& item, std::error_code code) {
    pendingBytes_ -= item.bytes->size();
    --pending_;
    if (item.completion) item.completion(code);
}
void DirectUdp::State::sendNext() {
    if (queue_.empty()) { sending_ = false; finishStop(); return; }
    sending_ = true;
    const auto& item = queue_.front();
    socket_.async_send_to(asio::buffer(*item.bytes), item.peer,
        [self = shared_from_this()](boost::system::error_code code, std::size_t) {
            auto item = std::move(self->queue_.front());
            self->queue_.pop_front();
            self->release(item, error(code));
            if (self->stopping_) {
                while (!self->queue_.empty()) {
                    auto canceled = std::move(self->queue_.front()); self->queue_.pop_front();
                    self->release(canceled, std::make_error_code(std::errc::operation_canceled));
                }
            }
            self->sendNext();
        });
}
void DirectUdp::State::receiveNext() {
    if (stopping_) { finishStop(); return; }
    receiving_ = true;
    socket_.async_receive_from(asio::buffer(receiveBuffer_), peer_,
        [self = shared_from_this()](boost::system::error_code code, std::size_t count) {
            self->receiving_ = false;
            if (!code && !self->stopping_ && self->receive_)
                self->receive_({self->peer_.address().to_string(), self->peer_.port()},
                    std::span<const std::byte>(self->receiveBuffer_.data(), count));
            // Ignore transient ICMP/reset errors and truncated oversized messages.
            self->receiveNext();
        });
}
void DirectUdp::State::stop(Completion complete) {
    stopping_ = true; // Reject admission before the executor processes cancellation.
    asio::post(strand_, [self = shared_from_this(), complete = std::move(complete)]() mutable {
        if (complete) self->stopped_.push_back(std::move(complete));
        boost::system::error_code ignored;
        self->socket_.cancel(ignored); self->socket_.close(ignored);
        self->finishStop();
    });
}
void DirectUdp::State::finishStop() {
    if (!stopping_ || receiving_ || sending_ || pending_ != 0) return;
    auto callbacks = std::move(stopped_);
    for (auto& callback : callbacks) callback({});
}
}
