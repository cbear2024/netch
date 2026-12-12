#pragma once
#include <cstddef>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <vector>

namespace netch {
class BufferPool {
    struct State {
        std::vector<std::vector<std::byte>> buffers;
        std::vector<std::size_t> free;
        std::mutex mutex;
        State(std::size_t count, std::size_t bytes) : buffers(count, std::vector<std::byte>(bytes)) {
            free.reserve(count);
            for (std::size_t i = 0; i < count; ++i) free.push_back(i);
        }
    };
public:
    class Lease {
    public:
        Lease(const Lease&) = delete;
        Lease& operator=(const Lease&) = delete;
        Lease(Lease&& other) noexcept : state_(std::move(other.state_)), index_(other.index_) {}
        Lease& operator=(Lease&& other) noexcept {
            if (this != &other) { release(); state_ = std::move(other.state_); index_ = other.index_; }
            return *this;
        }
        ~Lease() { release(); }
        std::span<std::byte> bytes() { return state_->buffers[index_]; }
    private:
        friend class BufferPool;
        Lease(std::shared_ptr<State> state, std::size_t index) : state_(std::move(state)), index_(index) {}
        void release() {
            if (!state_) return;
            // Release runs on the network executor; never in the ingress callback.
            std::lock_guard lock(state_->mutex);
            state_->free.push_back(index_);
        }
        std::shared_ptr<State> state_;
        std::size_t index_{};
    };
    BufferPool(std::size_t count, std::size_t bytes) : state_(std::make_shared<State>(count, bytes)) {}
    std::optional<Lease> tryAcquire() {
        std::unique_lock lock(state_->mutex, std::try_to_lock);
        if (!lock || state_->free.empty()) return {};
        const auto index = state_->free.back();
        state_->free.pop_back();
        return Lease(state_, index);
    }
private:
    std::shared_ptr<State> state_;
};
}
