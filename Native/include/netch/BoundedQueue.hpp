#pragma once
#include <cstddef>
#include <mutex>
#include <optional>
#include <vector>

namespace netch {
// Fixed storage, non-waiting admission. Contention is an explicit drop, never a wait
// behind a network operation. T should own buffers, not borrow driver memory.
template<class T> class BoundedQueue {
public:
    explicit BoundedQueue(std::size_t capacity) : slots_(capacity) {}
    bool tryPush(T value) {
        std::unique_lock lock(mutex_, std::try_to_lock);
        if (!lock || size_ == slots_.size()) return false;
        slots_[tail_].emplace(std::move(value));
        tail_ = (tail_ + 1) % slots_.size();
        ++size_;
        return true;
    }
    std::optional<T> tryPop() {
        std::unique_lock lock(mutex_, std::try_to_lock);
        if (!lock || size_ == 0) return {};
        auto value = std::move(slots_[head_]);
        slots_[head_].reset();
        head_ = (head_ + 1) % slots_.size();
        --size_;
        return value;
    }
private:
    std::vector<std::optional<T>> slots_;
    std::mutex mutex_;
    std::size_t head_{}, tail_{}, size_{};
};
}
